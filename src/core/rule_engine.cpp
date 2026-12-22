#include "core/rule_engine.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <memory>
#include <nlohmann/json.hpp>
#include <unordered_map>
#include <unordered_set>

namespace kazumi {
namespace {

using nlohmann::json;

// ---- Minimal tolerant HTML DOM ----
struct DomNode {
    std::string tag;  // lowercase; empty for text node
    std::string text;
    std::unordered_map<std::string, std::string> attrs;
    std::vector<std::unique_ptr<DomNode>> children;

    [[nodiscard]] bool isElement() const { return !tag.empty(); }

    std::string textContent() const {
        if (!isElement()) return text;
        std::string out;
        for (const auto& c : children) out += c->textContent();
        return out;
    }
};

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string decodeEntities(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '&') {
            if (in.compare(i, 5, "&amp;") == 0) { out.push_back('&'); i += 4; continue; }
            if (in.compare(i, 4, "&lt;") == 0) { out.push_back('<'); i += 3; continue; }
            if (in.compare(i, 4, "&gt;") == 0) { out.push_back('>'); i += 3; continue; }
            if (in.compare(i, 6, "&quot;") == 0) { out.push_back('"'); i += 5; continue; }
            if (in.compare(i, 6, "&nbsp;") == 0) { out.push_back(' '); i += 5; continue; }
        }
        out.push_back(in[i]);
    }
    return out;
}

bool isVoidTag(const std::string& t) {
    return t == "area" || t == "base" || t == "br" || t == "col" || t == "embed" ||
           t == "hr" || t == "img" || t == "input" || t == "link" || t == "meta" ||
           t == "param" || t == "source" || t == "track" || t == "wbr";
}

std::unique_ptr<DomNode> parseHtml(const std::string& html) {
    auto root = std::make_unique<DomNode>();
    root->tag = "#document";
    std::vector<DomNode*> stack{root.get()};

    size_t i = 0;
    const size_t n = html.size();
    while (i < n) {
        if (html[i] != '<') {
            size_t next = html.find('<', i);
            if (next == std::string::npos) next = n;
            auto txt = std::make_unique<DomNode>();
            txt->text = decodeEntities(html.substr(i, next - i));
            stack.back()->children.push_back(std::move(txt));
            i = next;
            continue;
        }
        // Comment or doctype
        if (html.compare(i, 4, "<!--") == 0) {
            size_t end = html.find("-->", i + 4);
            i = (end == std::string::npos) ? n : end + 3;
            continue;
        }
        if (i + 1 < n && (html[i + 1] == '!' || html[i + 1] == '?')) {
            size_t end = html.find('>', i + 2);
            i = (end == std::string::npos) ? n : end + 1;
            continue;
        }
        // Closing tag
        if (i + 1 < n && html[i + 1] == '/') {
            size_t end = html.find('>', i + 2);
            if (end == std::string::npos) break;
            std::string closeTag = toLower(trim(html.substr(i + 2, end - (i + 2))));
            for (size_t k = stack.size() - 1; k > 0; --k) {
                if (stack[k]->tag == closeTag) {
                    stack.resize(k);
                    break;
                }
            }
            i = end + 1;
            continue;
        }
        // Opening tag
        size_t p = i + 1;
        while (p < n && !std::isspace(static_cast<unsigned char>(html[p])) &&
               html[p] != '>' && html[p] != '/') {
            ++p;
        }
        std::string tag = toLower(html.substr(i + 1, p - (i + 1)));
        if (tag.empty()) { ++i; continue; }

        auto node = std::make_unique<DomNode>();
        node->tag = tag;
        bool selfClose = false;

        while (p < n) {
            while (p < n && std::isspace(static_cast<unsigned char>(html[p]))) ++p;
            if (p >= n) break;
            if (html[p] == '>') { ++p; break; }
            if (html[p] == '/' && p + 1 < n && html[p + 1] == '>') {
                selfClose = true;
                p += 2;
                break;
            }
            size_t kStart = p;
            while (p < n && html[p] != '=' && html[p] != '>' &&
                   !std::isspace(static_cast<unsigned char>(html[p]))) {
                ++p;
            }
            std::string key = toLower(html.substr(kStart, p - kStart));
            while (p < n && std::isspace(static_cast<unsigned char>(html[p]))) ++p;
            std::string val;
            if (p < n && html[p] == '=') {
                ++p;
                while (p < n && std::isspace(static_cast<unsigned char>(html[p]))) ++p;
                if (p < n && (html[p] == '"' || html[p] == '\'')) {
                    char q = html[p++];
                    size_t vStart = p;
                    while (p < n && html[p] != q) ++p;
                    val = decodeEntities(html.substr(vStart, p - vStart));
                    if (p < n) ++p;
                } else {
                    size_t vStart = p;
                    while (p < n && !std::isspace(static_cast<unsigned char>(html[p])) && html[p] != '>') ++p;
                    val = decodeEntities(html.substr(vStart, p - vStart));
                }
            }
            if (!key.empty()) node->attrs[key] = val;
        }

        // Skip raw script/style contents
        if ((tag == "script" || tag == "style") && !selfClose) {
            std::string closeNeedle = "</" + tag;
            std::string lowerRest = toLower(html.substr(p));
            size_t closePos = lowerRest.find(closeNeedle);
            if (closePos == std::string::npos) {
                i = n;
            } else {
                size_t gt = html.find('>', p + closePos);
                i = (gt == std::string::npos) ? n : gt + 1;
            }
            continue;
        }

        DomNode* rawPtr = node.get();
        stack.back()->children.push_back(std::move(node));
        if (!selfClose && !isVoidTag(tag)) {
            stack.push_back(rawPtr);
        }
        i = p;
    }
    return root;
}

// ---- Lightweight XPath subset evaluator (Kazumi rules) ----
struct XPathAttrCondition {
    enum class Op { Eq, Contains, StartsWith };
    Op op = Op::Eq;
    std::string key;
    std::string value;
};

struct XPathStep {
    bool recursive = false;  // // vs /
    bool self = false;       // "."
    bool unsupported = false;
    std::string tag;         // element name, "*", "@attr", or "text()"
    int index1 = 0;          // 1-based [n], 0 = unused
    bool textEquals = false;
    std::string textValue;
    std::vector<XPathAttrCondition> attrConditions;
};

void stripQuotes(std::string& s) {
    s = trim(s);
    if (s.size() >= 2 && (s.front() == '\'' || s.front() == '"') && s.back() == s.front()) {
        s = s.substr(1, s.size() - 2);
    }
}

void parseAttrCall(XPathStep& st, const std::string& pred, XPathAttrCondition::Op op) {
    const size_t open = pred.find('(');
    const size_t at = pred.find('@', open == std::string::npos ? 0 : open);
    const size_t comma = pred.find(',', at == std::string::npos ? 0 : at);
    if (open == std::string::npos || at == std::string::npos || comma == std::string::npos) {
        st.unsupported = true;
        return;
    }
    XPathAttrCondition cond;
    cond.op = op;
    cond.key = toLower(trim(pred.substr(at + 1, comma - at - 1)));
    std::string rhs = trim(pred.substr(comma + 1));
    if (!rhs.empty() && rhs.back() == ')') rhs.pop_back();
    stripQuotes(rhs);
    cond.value = rhs;
    if (cond.key.empty()) {
        st.unsupported = true;
        return;
    }
    st.attrConditions.push_back(std::move(cond));
}

void parseXPathPredicate(XPathStep& st, const std::string& predRaw) {
    const std::string pred = trim(predRaw);
    if (pred.empty()) return;
    if (std::all_of(pred.begin(), pred.end(),
                    [](unsigned char ch) { return std::isdigit(ch) != 0; })) {
        st.index1 = std::stoi(pred);
        return;
    }
    if (pred.rfind("contains(", 0) == 0) {
        parseAttrCall(st, pred, XPathAttrCondition::Op::Contains);
        return;
    }
    if (pred.rfind("starts-with(", 0) == 0) {
        parseAttrCall(st, pred, XPathAttrCondition::Op::StartsWith);
        return;
    }
    if (pred.rfind("text()", 0) == 0) {
        const size_t eq = pred.find('=');
        if (eq == std::string::npos) {
            st.unsupported = true;
            return;
        }
        std::string val = trim(pred.substr(eq + 1));
        stripQuotes(val);
        st.textEquals = true;
        st.textValue = val;
        return;
    }
    if (!pred.empty() && pred[0] == '@') {
        const size_t eq = pred.find('=');
        if (eq == std::string::npos) {
            st.unsupported = true;
            return;
        }
        XPathAttrCondition cond;
        cond.op = XPathAttrCondition::Op::Eq;
        cond.key = toLower(trim(pred.substr(1, eq - 1)));
        std::string val = trim(pred.substr(eq + 1));
        stripQuotes(val);
        cond.value = val;
        st.attrConditions.push_back(std::move(cond));
        return;
    }
    // Axes / functions outside the documented subset make this step unmatchable
    // instead of silently widening the selector (which would return wrong rows).
    st.unsupported = true;
}

std::vector<XPathStep> parseXPath(const std::string& exprRaw) {
    std::string expr = trim(exprRaw);
    std::vector<XPathStep> steps;
    if (expr.empty()) return steps;
    if (expr == ".") {
        XPathStep st;
        st.self = true;
        st.tag = ".";
        steps.push_back(std::move(st));
        return steps;
    }
    if (expr.rfind(".//", 0) == 0) expr = expr.substr(1);
    else if (expr.rfind("./", 0) == 0) expr = expr.substr(1);

    size_t i = 0;
    const size_t n = expr.size();
    while (i < n) {
        XPathStep st;
        if (expr.compare(i, 2, "//") == 0) {
            st.recursive = true;
            i += 2;
        } else if (expr[i] == '/') {
            st.recursive = false;
            i += 1;
        }
        if (i >= n) break;

        // Read segment up to next '/' outside brackets/quotes
        size_t start = i;
        int bracket = 0;
        char quote = 0;
        while (i < n) {
            char c = expr[i];
            if (quote) {
                if (c == quote) quote = 0;
            } else if (c == '\'' || c == '"') {
                quote = c;
            } else if (c == '[') {
                ++bracket;
            } else if (c == ']') {
                --bracket;
            } else if (c == '/' && bracket == 0) {
                break;
            }
            ++i;
        }
        std::string seg = expr.substr(start, i - start);
        size_t br = seg.find('[');
        std::string head = trim(br == std::string::npos ? seg : seg.substr(0, br));
        if (head == ".") {
            st.self = true;
            st.tag = ".";
        } else if (head.empty()) {
            st.unsupported = true;
        } else if (head == "text()") {
            st.tag = "text()";
        } else if (head[0] == '@') {
            st.tag = toLower(head);
        } else {
            st.tag = toLower(head);
        }

        size_t p = br;
        while (p != std::string::npos && p < seg.size()) {
            while (p < seg.size() && std::isspace(static_cast<unsigned char>(seg[p]))) ++p;
            if (p >= seg.size()) break;
            if (seg[p] != '[') {
                st.unsupported = true;
                break;
            }
            char q = 0;
            bool esc = false;
            size_t close = std::string::npos;
            for (size_t k = p + 1; k < seg.size(); ++k) {
                const char c = seg[k];
                if (esc) {
                    esc = false;
                } else if (c == '\\') {
                    esc = true;
                } else if (q) {
                    if (c == q) q = 0;
                } else if (c == '\'' || c == '"') {
                    q = c;
                } else if (c == ']') {
                    close = k;
                    break;
                }
            }
            if (close == std::string::npos) {
                st.unsupported = true;
                break;
            }
            parseXPathPredicate(st, seg.substr(p + 1, close - p - 1));
            p = close + 1;
        }
        steps.push_back(std::move(st));
    }
    return steps;
}

std::vector<std::string> splitXPathUnion(const std::string& expr) {
    std::vector<std::string> parts;
    size_t start = 0;
    int bracket = 0;
    char quote = 0;
    for (size_t i = 0; i < expr.size(); ++i) {
        const char c = expr[i];
        if (quote) {
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
        } else if (c == '[') {
            ++bracket;
        } else if (c == ']') {
            --bracket;
        } else if (c == '|' && bracket == 0) {
            const std::string part = trim(expr.substr(start, i - start));
            if (!part.empty()) parts.push_back(part);
            start = i + 1;
        }
    }
    const std::string tail = trim(expr.substr(start));
    if (!tail.empty()) parts.push_back(tail);
    return parts;
}

bool matchNode(const DomNode* node, const XPathStep& st) {
    if (!node || !node->isElement()) return false;
    if (st.unsupported) return false;
    if (st.self) return true;
    if (st.tag != "*" && node->tag != st.tag) return false;
    for (const auto& cond : st.attrConditions) {
        auto it = node->attrs.find(cond.key);
        if (it == node->attrs.end()) return false;
        if (cond.op == XPathAttrCondition::Op::Eq) {
            if (it->second != cond.value) return false;
        } else if (cond.op == XPathAttrCondition::Op::Contains) {
            if (it->second.find(cond.value) == std::string::npos) return false;
        } else {
            if (it->second.rfind(cond.value, 0) != 0) return false;
        }
    }
    if (st.textEquals && trim(node->textContent()) != st.textValue) return false;
    return true;
}

std::vector<const DomNode*> matchChildren(const DomNode* parent, const XPathStep& st) {
    std::vector<const DomNode*> local;
    for (const auto& ch : parent->children) {
        if (ch->isElement() && matchNode(ch.get(), st)) local.push_back(ch.get());
    }
    return local;
}

void appendIndexed(std::vector<const DomNode*>& out, const std::vector<const DomNode*>& local,
                   int index1) {
    if (index1 > 0) {
        if (static_cast<size_t>(index1) <= local.size()) {
            out.push_back(local[static_cast<size_t>(index1 - 1)]);
        }
        return;
    }
    out.insert(out.end(), local.begin(), local.end());
}

// `//div[2]` means "a div that is the second div child of its parent" for every
// parent in the subtree, not "the second div in the whole document".
void collectRecursiveForParent(const DomNode* parent, const XPathStep& st,
                               std::vector<const DomNode*>& out) {
    const auto local = matchChildren(parent, st);
    appendIndexed(out, local, st.index1);
    for (const auto& ch : parent->children) {
        if (ch->isElement()) collectRecursiveForParent(ch.get(), st, out);
    }
}

std::vector<const DomNode*> selectXPathNodes(const DomNode* root,
                                             const std::vector<XPathStep>& steps) {
    std::vector<const DomNode*> cur{root};
    for (const auto& st : steps) {
        std::vector<const DomNode*> next;
        for (const DomNode* node : cur) {
            if (st.self) {
                next.push_back(node);
                continue;
            }
            if (st.unsupported) continue;
            if (st.recursive) {
                collectRecursiveForParent(node, st, next);
            } else {
                const auto local = matchChildren(node, st);
                appendIndexed(next, local, st.index1);
            }
        }
        cur = std::move(next);
        if (cur.empty()) break;
    }
    return cur;
}

std::vector<const DomNode*> evalXPathNodes(const DomNode* root, const std::string& expr) {
    std::vector<const DomNode*> out;
    std::unordered_set<const DomNode*> seen;
    for (const auto& part : splitXPathUnion(expr)) {
        const auto steps = parseXPath(part);
        if (steps.empty()) continue;
        for (const DomNode* node : selectXPathNodes(root, steps)) {
            if (seen.insert(node).second) out.push_back(node);
        }
    }
    return out;
}

std::string directText(const DomNode* node) {
    std::string out;
    for (const auto& ch : node->children) {
        if (!ch->isElement()) out += ch->text;
    }
    return trim(out);
}

std::vector<std::string> evalXPathStrings(const DomNode* root, const std::string& expr,
                                          bool linkResult = false) {
    std::vector<std::string> out;
    std::unordered_set<const DomNode*> seen;
    for (const auto& part : splitXPathUnion(expr)) {
        auto steps = parseXPath(part);
        if (steps.empty()) continue;
        std::string terminalAttr;
        bool terminalText = false;
        if (steps.back().tag == "text()") {
            terminalText = true;
            steps.pop_back();
        } else if (!steps.back().tag.empty() && steps.back().tag[0] == '@') {
            terminalAttr = steps.back().tag.substr(1);
            steps.pop_back();
        }
        if (steps.empty()) continue;

        for (const DomNode* node : selectXPathNodes(root, steps)) {
            if (!seen.insert(node).second) continue;
            if (!terminalAttr.empty()) {
                auto it = node->attrs.find(terminalAttr);
                if (it != node->attrs.end()) {
                    const std::string val = trim(it->second);
                    if (!val.empty()) out.push_back(val);
                }
                continue;
            }
            if (terminalText) {
                const std::string val = directText(node);
                if (!val.empty()) out.push_back(val);
                continue;
            }
            if (linkResult) {
                auto it = node->attrs.find("href");
                if (it != node->attrs.end()) {
                    const std::string href = trim(it->second);
                    if (!href.empty()) {
                        out.push_back(href);
                        continue;
                    }
                }
            }
            std::string t = trim(node->textContent());
            if (!t.empty()) out.push_back(std::move(t));
        }
    }
    return out;
}

// ---- JSONPath subset used by Kazumi API rules ----
struct JsonPathSegment {
    enum class Kind { Key, Index, Wildcard } kind = Kind::Key;
    std::string key;
    size_t index = 0;
};

bool isJsonPathNameChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$' || c == '-';
}

bool parseJsonPath(const std::string& expr, std::vector<JsonPathSegment>& out,
                   std::string& error) {
    if (expr.empty() || expr[0] != '$') {
        error = "JSONPath 必须以 $ 开头: " + expr;
        return false;
    }
    size_t i = 1;
    while (i < expr.size()) {
        const char c = expr[i];
        if (c == '.') {
            ++i;
            const size_t start = i;
            while (i < expr.size() && isJsonPathNameChar(expr[i])) ++i;
            if (i == start) {
                error = "不支持的 JSONPath: " + expr;
                return false;
            }
            JsonPathSegment seg;
            seg.kind = JsonPathSegment::Kind::Key;
            seg.key = expr.substr(start, i - start);
            out.push_back(std::move(seg));
            continue;
        }
        if (c == '[') {
            ++i;
            const size_t start = i;
            char quote = 0;
            bool esc = false;
            size_t close = std::string::npos;
            for (; i < expr.size(); ++i) {
                const char ch = expr[i];
                if (esc) {
                    esc = false;
                } else if (ch == '\\') {
                    esc = true;
                } else if (quote) {
                    if (ch == quote) quote = 0;
                } else if (ch == '\'' || ch == '"') {
                    quote = ch;
                } else if (ch == ']') {
                    close = i;
                    break;
                }
            }
            if (close == std::string::npos) {
                error = "JSONPath 缺少 ]: " + expr;
                return false;
            }
            const std::string content = trim(expr.substr(start, close - start));
            JsonPathSegment seg;
            if (content == "*") {
                seg.kind = JsonPathSegment::Kind::Wildcard;
            } else if (!content.empty() &&
                       std::all_of(content.begin(), content.end(),
                                   [](unsigned char ch) { return std::isdigit(ch) != 0; })) {
                seg.kind = JsonPathSegment::Kind::Index;
                seg.index = static_cast<size_t>(std::stoul(content));
            } else if (content.size() >= 2 &&
                       ((content.front() == '\'' && content.back() == '\'') ||
                        (content.front() == '"' && content.back() == '"'))) {
                seg.kind = JsonPathSegment::Kind::Key;
                seg.key = content.substr(1, content.size() - 2);
            } else {
                error = "不支持的 JSONPath 片段: [" + content + "]: " + expr;
                return false;
            }
            out.push_back(std::move(seg));
            i = close + 1;
            continue;
        }
        error = "不支持的 JSONPath: " + expr;
        return false;
    }
    return true;
}

bool readJsonPath(const json& root, const std::string& expr, std::vector<const json*>& out,
                  std::string* error = nullptr) {
    std::vector<JsonPathSegment> segments;
    std::string err;
    if (!parseJsonPath(expr, segments, err)) {
        if (error) *error = err;
        return false;
    }
    std::vector<const json*> cur{&root};
    for (const auto& seg : segments) {
        std::vector<const json*> next;
        for (const json* node : cur) {
            if (seg.kind == JsonPathSegment::Kind::Key) {
                if (node->is_object()) {
                    auto it = node->find(seg.key);
                    if (it != node->end()) next.push_back(&(*it));
                }
            } else if (seg.kind == JsonPathSegment::Kind::Index) {
                if (node->is_array() && seg.index < node->size()) {
                    next.push_back(&(*node)[seg.index]);
                }
            } else {
                if (node->is_array()) {
                    for (const auto& item : *node) next.push_back(&item);
                } else if (node->is_object()) {
                    for (auto it = node->begin(); it != node->end(); ++it) next.push_back(&(*it));
                }
            }
        }
        cur = std::move(next);
        if (cur.empty()) break;
    }
    out = std::move(cur);
    return true;
}

bool readJsonPathFirst(const json& root, const std::string& expr, const json*& out,
                       std::string& error) {
    std::vector<const json*> values;
    if (!readJsonPath(root, expr, values, &error)) return false;
    out = values.empty() ? nullptr : values.front();
    return true;
}

std::string scalarText(const json& value) {
    if (value.is_null()) return {};
    if (value.is_string()) return trim(value.get<std::string>());
    return value.dump();
}

std::string replaceAll(std::string text, const std::string& needle, const std::string& with) {
    if (needle.empty()) return text;
    size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        text.replace(pos, needle.size(), with);
        pos += with.size();
    }
    return text;
}

// ---- API rule request templates ----
bool isTemplateNameStart(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool isTemplateNameChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// Mirrors upstream `(?<![A-Za-z0-9_])@([A-Za-z_][A-Za-z0-9_]*)`.
bool renderTemplate(const std::string& tmpl, const std::map<std::string, std::string>& vars,
                    bool encode, std::string& out, std::string& error) {
    out.clear();
    out.reserve(tmpl.size());
    for (size_t i = 0; i < tmpl.size();) {
        const bool boundary = i == 0 || (std::isalnum(static_cast<unsigned char>(tmpl[i - 1])) == 0 &&
                                         tmpl[i - 1] != '_');
        if (tmpl[i] == '@' && boundary && i + 1 < tmpl.size() && isTemplateNameStart(tmpl[i + 1])) {
            size_t j = i + 1;
            while (j < tmpl.size() && isTemplateNameChar(tmpl[j])) ++j;
            const std::string name = tmpl.substr(i + 1, j - i - 1);
            auto it = vars.find(name);
            if (it == vars.end()) {
                error = "缺少模板变量 @" + name;
                return false;
            }
            out += encode ? RuleEngine::urlEncode(it->second) : it->second;
            i = j;
            continue;
        }
        out.push_back(tmpl[i++]);
    }
    return true;
}

std::string templateVariableName(const std::string& text) {
    if (text.size() < 2 || text[0] != '@' || !isTemplateNameStart(text[1])) return {};
    size_t i = 2;
    while (i < text.size() && isTemplateNameChar(text[i])) ++i;
    return i == text.size() ? text.substr(1) : std::string{};
}

bool renderJsonValue(const json& value, const std::map<std::string, std::string>& vars,
                     json& out, std::string& error) {
    if (value.is_string()) {
        const std::string text = value.get<std::string>();
        const std::string name = templateVariableName(text);
        if (!name.empty()) {
            auto it = vars.find(name);
            if (it == vars.end()) {
                error = "缺少模板变量 @" + name;
                return false;
            }
            out = it->second;
            return true;
        }
        std::string rendered;
        if (!renderTemplate(text, vars, false, rendered, error)) return false;
        out = rendered;
        return true;
    }
    if (value.is_array()) {
        out = json::array();
        for (const auto& item : value) {
            json rendered;
            if (!renderJsonValue(item, vars, rendered, error)) return false;
            out.push_back(std::move(rendered));
        }
        return true;
    }
    if (value.is_object()) {
        out = json::object();
        for (auto it = value.begin(); it != value.end(); ++it) {
            json rendered;
            if (!renderJsonValue(it.value(), vars, rendered, error)) return false;
            out[it.key()] = std::move(rendered);
        }
        return true;
    }
    out = value;
    return true;
}

bool renderQueryPairs(const std::vector<std::pair<std::string, std::string>>& pairs,
                      const std::map<std::string, std::string>& vars,
                      std::vector<std::pair<std::string, std::string>>& out,
                      std::string& error) {
    for (const auto& [rawKey, rawValue] : pairs) {
        std::string key;
        std::string value;
        if (!renderTemplate(rawKey, vars, false, key, error)) return false;
        if (!renderTemplate(rawValue, vars, false, value, error)) return false;
        out.emplace_back(RuleEngine::urlEncode(key), RuleEngine::urlEncode(value));
    }
    return true;
}

bool appendEncodedQuery(const std::string& url,
                        const std::vector<std::pair<std::string, std::string>>& pairs,
                        bool replaceExisting, std::string& out) {
    std::string base = url;
    std::string fragment;
    const size_t hash = base.find('#');
    if (hash != std::string::npos) {
        fragment = base.substr(hash);
        base = base.substr(0, hash);
    }
    std::string path = base;
    std::vector<std::pair<std::string, std::string>> encoded;
    const size_t q = base.find('?');
    if (q != std::string::npos) {
        path = base.substr(0, q);
        const std::string existing = base.substr(q + 1);
        size_t start = 0;
        while (start <= existing.size() && !existing.empty()) {
            const size_t amp = existing.find('&', start);
            const std::string part =
                existing.substr(start, amp == std::string::npos ? std::string::npos : amp - start);
            if (!part.empty()) {
                const size_t eq = part.find('=');
                encoded.emplace_back(eq == std::string::npos ? part : part.substr(0, eq),
                                     eq == std::string::npos ? std::string{} : part.substr(eq + 1));
            }
            if (amp == std::string::npos) break;
            start = amp + 1;
        }
    }
    for (const auto& pair : pairs) {
        bool replaced = false;
        if (replaceExisting) {
            for (auto& old : encoded) {
                if (old.first == pair.first) {
                    old.second = pair.second;
                    replaced = true;
                    break;
                }
            }
        }
        if (!replaced) encoded.push_back(pair);
    }
    out = path;
    if (!encoded.empty()) {
        out.push_back('?');
        for (size_t i = 0; i < encoded.size(); ++i) {
            if (i) out.push_back('&');
            out += encoded[i].first;
            if (!encoded[i].second.empty()) {
                out.push_back('=');
                out += encoded[i].second;
            }
        }
    }
    out += fragment;
    return true;
}

bool hasHeader(const std::vector<std::pair<std::string, std::string>>& headers,
               const std::string& name) {
    const std::string lower = toLower(name);
    for (const auto& [k, v] : headers) {
        (void)v;
        if (toLower(k) == lower) return true;
    }
    return false;
}

ApiRequestConfig parseRequestConfig(const json& input) {
    ApiRequestConfig cfg;
    if (!input.is_object()) return cfg;
    auto str = [&](const char* key, const std::string& fallback) {
        return input.contains(key) && input[key].is_string()
                   ? input[key].get<std::string>()
                   : fallback;
    };
    cfg.method = str("method", "GET");
    for (char& c : cfg.method) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    cfg.url = str("url", "");
    auto readMap = [&](const char* key, std::vector<std::pair<std::string, std::string>>& out) {
        if (!input.contains(key) || !input[key].is_object()) return;
        for (auto it = input[key].begin(); it != input[key].end(); ++it) {
            out.emplace_back(it.key(), scalarText(it.value()));
        }
    };
    readMap("headers", cfg.headers);
    readMap("query", cfg.query);
    const std::string bodyType = str("bodyType", "none");
    if (bodyType == "json" || bodyType == "form") cfg.bodyType = bodyType;
    if (input.contains("body") && !input["body"].is_null()) cfg.bodyJson = input["body"].dump();
    return cfg;
}

ApiEpisodePageConfig parseEpisodePageConfig(const json& input) {
    ApiEpisodePageConfig cfg;
    if (!input.is_object()) return cfg;
    if (input.contains("url") && input["url"].is_string()) cfg.url = input["url"].get<std::string>();
    if (input.contains("query") && input["query"].is_object()) {
        for (auto it = input["query"].begin(); it != input["query"].end(); ++it) {
            cfg.query.emplace_back(it.key(), scalarText(it.value()));
        }
    }
    return cfg;
}

bool buildApiHttpRequest(const KazumiRule& rule, const ApiRequestConfig& cfg,
                         const std::map<std::string, std::string>& vars, HttpRequest& req,
                         std::string& error) {
    if (cfg.method != "GET" && cfg.method != "POST") {
        error = "仅支持 GET/POST，当前为 " + cfg.method;
        return false;
    }
    if (trim(cfg.url).empty()) {
        error = "API 请求 URL 不能为空";
        return false;
    }
    std::string url;
    if (!renderTemplate(trim(cfg.url), vars, true, url, error)) return false;
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
        error = "API 请求 URL 无效: " + url;
        return false;
    }
    std::vector<std::pair<std::string, std::string>> query;
    if (!renderQueryPairs(cfg.query, vars, query, error)) return false;
    appendEncodedQuery(url, query, false, req.url);
    req.method = cfg.method;
    req.headers.clear();
    for (const auto& [rawKey, rawValue] : cfg.headers) {
        std::string key;
        std::string value;
        if (!renderTemplate(rawKey, vars, false, key, error)) return false;
        if (!renderTemplate(rawValue, vars, false, value, error)) return false;
        if (!key.empty()) req.headers.emplace_back(key, value);
    }
    if (!hasHeader(req.headers, "Referer") && !rule.baseUrl.empty()) {
        std::string referer = rule.baseUrl;
        while (!referer.empty() && referer.back() == '/') referer.pop_back();
        req.headers.emplace_back("Referer", referer + "/");
    }
    if (!rule.userAgent.empty() && !hasHeader(req.headers, "User-Agent")) {
        req.headers.emplace_back("User-Agent", rule.userAgent);
    }
    req.body.clear();
    if (cfg.method == "POST" && cfg.bodyType != "none") {
        json body;
        if (!cfg.bodyJson.empty()) {
            try {
                body = json::parse(cfg.bodyJson);
            } catch (const std::exception& e) {
                error = std::string("API body 模板无效: ") + e.what();
                return false;
            }
            json rendered;
            if (!renderJsonValue(body, vars, rendered, error)) return false;
            body = std::move(rendered);
        } else {
            body = json::object();
        }
        if (cfg.bodyType == "json") {
            req.body = body.is_null() ? std::string{} : body.dump();
            if (!hasHeader(req.headers, "Content-Type")) {
                req.headers.emplace_back("Content-Type", "application/json");
            }
        } else {
            if (!hasHeader(req.headers, "Content-Type")) {
                req.headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
            }
            if (body.is_object()) {
                bool first = true;
                for (auto it = body.begin(); it != body.end(); ++it) {
                    if (!first) req.body.push_back('&');
                    first = false;
                    req.body += RuleEngine::urlEncode(it.key());
                    req.body.push_back('=');
                    req.body += RuleEngine::urlEncode(scalarText(it.value()));
                }
            } else if (body.is_string()) {
                req.body = body.get<std::string>();
            }
        }
    }
    return true;
}

std::vector<std::string> splitLiteral(const std::string& text, const std::string& sep) {
    std::vector<std::string> out;
    if (sep.empty()) {
        out.push_back(text);
        return out;
    }
    size_t start = 0;
    while (true) {
        const size_t pos = text.find(sep, start);
        if (pos == std::string::npos) {
            out.push_back(text.substr(start));
            break;
        }
        out.push_back(text.substr(start, pos - start));
        start = pos + sep.size();
    }
    return out;
}

std::string withEpisodeIndex(int oneBased) {
    return "第" + std::to_string(oneBased) + "集";
}

bool resolveEpisodePageUrl(const KazumiRule& rule, const ApiChapterConfig& cfg,
                           const std::map<std::string, std::string>& rootVars,
                           const std::string& rawUrl, int roadIndex, int episodeIndex,
                           std::string& out, std::string& error) {
    if (!cfg.hasEpisodePage) {
        out = rawUrl.empty() ? std::string{} : RuleEngine::resolveUrl(rule.baseUrl, rawUrl);
        return true;
    }
    if (trim(cfg.episodePage.url).empty()) {
        error = "播放页地址模板不能为空";
        return false;
    }
    std::map<std::string, std::string> vars = rootVars;
    vars["episodeUrl"] = rawUrl;
    vars["roadIndex"] = std::to_string(roadIndex);
    vars["roadNumber"] = std::to_string(roadIndex + 1);
    vars["episodeIndex"] = std::to_string(episodeIndex);
    vars["episodeNumber"] = std::to_string(episodeIndex + 1);
    std::string pageUrl;
    if (!renderTemplate(trim(cfg.episodePage.url), vars, true, pageUrl, error)) return false;
    std::vector<std::pair<std::string, std::string>> query;
    if (!renderQueryPairs(cfg.episodePage.query, vars, query, error)) return false;
    std::string merged;
    appendEncodedQuery(pageUrl, query, true, merged);
    out = RuleEngine::resolveUrl(rule.baseUrl, merged);
    return true;
}

std::string jsonStr(const json& obj, const char* key) {
    auto it = obj.find(key);
    return (it != obj.end() && it->is_string()) ? it->get<std::string>() : "";
}

bool jsonBool(const json& obj, const char* key, bool fallback) {
    auto it = obj.find(key);
    return (it != obj.end() && it->is_boolean()) ? it->get<bool>() : fallback;
}

int jsonInt(const json& obj, const char* key, int fallback) {
    auto it = obj.find(key);
    if (it == obj.end()) return fallback;
    if (it->is_number_integer()) return it->get<int>();
    if (it->is_string()) {
        try { return std::stoi(it->get<std::string>()); } catch (...) { return fallback; }
    }
    return fallback;
}

}  // namespace

RuleEngine::RuleEngine(IHttpClient& http) : http_(http) {}

RuleParseResult RuleEngine::parseRuleJson(const std::string& jsonText) {
    RuleParseResult res;
    try {
        auto j = json::parse(jsonText);
        if (!j.is_object()) {
            res.error = "rule json root is not object";
            return res;
        }
        res.rule.name = jsonStr(j, "name");
        res.rule.baseUrl = jsonStr(j, "baseURL");
        res.rule.searchUrl = jsonStr(j, "searchURL");
        res.rule.searchList = jsonStr(j, "searchList");
        res.rule.searchName = jsonStr(j, "searchName");
        res.rule.searchResult = jsonStr(j, "searchResult");
        res.rule.chapterRoads = jsonStr(j, "chapterRoads");
        res.rule.chapterResult = jsonStr(j, "chapterResult");
        res.rule.userAgent = jsonStr(j, "userAgent");
        res.rule.referer = jsonStr(j, "referer");
        res.rule.usePost = jsonBool(j, "usePost", false);
        res.rule.staticVideoUnsupported = jsonBool(j, "staticVideoUnsupported", false);
        res.rule.searchMode = jsonStr(j, "searchMode") == "api" ? "api" : "xpath";
        res.rule.chapterMode = jsonStr(j, "chapterMode") == "api" ? "api" : "xpath";

        if (j.contains("searchApiConfig") && j["searchApiConfig"].is_object()) {
            const auto& in = j["searchApiConfig"];
            auto& cfg = res.rule.searchApiConfig;
            cfg.request = parseRequestConfig(in.contains("request") ? in["request"] : json::object());
            if (in.contains("listPath") && in["listPath"].is_string()) cfg.listPath = in["listPath"];
            if (in.contains("namePath") && in["namePath"].is_string()) cfg.namePath = in["namePath"];
            if (in.contains("sourcePath") && in["sourcePath"].is_string()) cfg.sourcePath = in["sourcePath"];
            if (in.contains("sourceTemplate") && in["sourceTemplate"].is_string()) {
                cfg.sourceTemplate = trim(in["sourceTemplate"].get<std::string>());
            }
        }
        if (j.contains("chapterApiConfig") && j["chapterApiConfig"].is_object()) {
            const auto& in = j["chapterApiConfig"];
            auto& cfg = res.rule.chapterApiConfig;
            cfg.request = parseRequestConfig(in.contains("request") ? in["request"] : json::object());
            if (in.contains("format") && in["format"].is_string() && in["format"] == "delimited") {
                cfg.format = "delimited";
            }
            auto setStr = [&](const char* key, std::string& dst) {
                if (in.contains(key) && in[key].is_string()) dst = in[key];
            };
            setStr("roadsPath", cfg.roadsPath);
            setStr("roadNamePath", cfg.roadNamePath);
            setStr("episodesPath", cfg.episodesPath);
            setStr("episodeNamePath", cfg.episodeNamePath);
            setStr("episodeUrlPath", cfg.episodeUrlPath);
            setStr("roadNamesPath", cfg.roadNamesPath);
            setStr("roadEpisodesPath", cfg.roadEpisodesPath);
            setStr("roadSeparator", cfg.roadSeparator);
            setStr("episodeSeparator", cfg.episodeSeparator);
            setStr("fieldSeparator", cfg.fieldSeparator);
            if (in.contains("variables") && in["variables"].is_object()) {
                for (auto it = in["variables"].begin(); it != in["variables"].end(); ++it) {
                    cfg.variables[it.key()] = scalarText(it.value());
                }
            }
            if (in.contains("episodePage") && in["episodePage"].is_object()) {
                cfg.hasEpisodePage = true;
                cfg.episodePage = parseEpisodePageConfig(in["episodePage"]);
            }
        }
        if (j.contains("antiCrawlerConfig") && j["antiCrawlerConfig"].is_object()) {
            const auto& ac = j["antiCrawlerConfig"];
            auto& cfg = res.rule.antiCrawlerConfig;
            cfg.enabled = jsonBool(ac, "enabled", false);
            cfg.captchaType = jsonInt(ac, "captchaType", 1);
            cfg.captchaDetectType = jsonInt(ac, "captchaDetectType", 1);
            cfg.captchaImage = jsonStr(ac, "captchaImage");
            cfg.captchaInput = jsonStr(ac, "captchaInput");
            cfg.captchaButton = jsonStr(ac, "captchaButton");
            cfg.captchaDetectValue = jsonStr(ac, "captchaDetectValue");
            cfg.captchaScript = jsonStr(ac, "captchaScript");
        }
        res.rule.antiCrawler = res.rule.antiCrawlerConfig.enabled;

        if (res.rule.name.empty()) {
            res.error = "rule missing required name";
        } else if (res.rule.searchMode == "api") {
            if (trim(res.rule.searchApiConfig.request.url).empty()) {
                res.error = "API 规则缺少 searchApiConfig.request.url";
            }
        } else if (res.rule.searchUrl.empty()) {
            res.error = "rule missing required name or searchURL";
        }
        if (res.error.empty() && res.rule.chapterMode == "api" &&
            trim(res.rule.chapterApiConfig.request.url).empty()) {
            res.error = "API 规则缺少 chapterApiConfig.request.url";
        }
    } catch (const std::exception& e) {
        res.error = std::string("rule parse error: ") + e.what();
    }
    return res;
}

std::string RuleEngine::resolveUrl(const std::string& baseUrl, const std::string& href) {
    if (href.empty()) return {};
    if (href.rfind("http://", 0) == 0 || href.rfind("https://", 0) == 0) return href;
    const size_t schemeEnd = baseUrl.find("://");
    if (schemeEnd == std::string::npos) {
        std::string base = baseUrl;
        while (!base.empty() && base.back() == '/') base.pop_back();
        if (href.front() == '/') return base + href;
        return base + "/" + href;
    }
    const std::string scheme = baseUrl.substr(0, schemeEnd);
    const size_t authorityStart = schemeEnd + 3;
    const size_t pathStart = baseUrl.find_first_of("/?#", authorityStart);
    const std::string origin = pathStart == std::string::npos
                                   ? baseUrl
                                   : baseUrl.substr(0, pathStart);
    if (href.rfind("//", 0) == 0) return scheme + ":" + href;
    if (href.front() == '?') {
        std::string basePath = "/";
        if (pathStart != std::string::npos && baseUrl[pathStart] == '/') {
            const size_t end = baseUrl.find_first_of("?#", pathStart);
            basePath = baseUrl.substr(pathStart, end == std::string::npos ? std::string::npos
                                                                          : end - pathStart);
        }
        return origin + basePath + href;
    }
    if (href.front() == '#') {
        std::string withoutFragment = baseUrl.substr(0, baseUrl.find('#'));
        return withoutFragment + href;
    }
    if (href.front() == '/') return origin + href;
    std::string basePath = "/";
    if (pathStart != std::string::npos && baseUrl[pathStart] == '/') {
        const size_t end = baseUrl.find_first_of("?#", pathStart);
        basePath = baseUrl.substr(pathStart, end == std::string::npos ? std::string::npos
                                                                      : end - pathStart);
    }
    // RFC 3986 relative resolution: drop everything after the last '/'.
    const size_t slash = basePath.rfind('/');
    std::string directory = slash == std::string::npos ? "/" : basePath.substr(0, slash + 1);
    return origin + directory + href;
}

std::string RuleEngine::urlEncode(const std::string& text) {
    std::string out;
    out.reserve(text.size() * 3);
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            char buf[4];
            std::snprintf(buf, sizeof(buf), "%%%02X", c);
            out += buf;
        }
    }
    return out;
}

SearchResult RuleEngine::parseApiSearchJson(const KazumiRule& rule, const std::string& jsonText) {
    SearchResult res;
    json doc;
    try {
        doc = json::parse(jsonText);
    } catch (const std::exception& e) {
        res.error = std::string("API 搜索响应不是有效 JSON: ") + e.what();
        return res;
    }
    std::vector<const json*> nodes;
    std::string error;
    if (!readJsonPath(doc, rule.searchApiConfig.listPath, nodes, &error)) {
        res.error = "搜索 listPath " + error;
        return res;
    }
    for (const json* node : nodes) {
        if (!node) continue;
        const json* nameNode = nullptr;
        const json* sourceNode = nullptr;
        if (!readJsonPathFirst(*node, rule.searchApiConfig.namePath, nameNode, error)) {
            res.error = "搜索 namePath " + error;
            return res;
        }
        if (!readJsonPathFirst(*node, rule.searchApiConfig.sourcePath, sourceNode, error)) {
            res.error = "搜索 sourcePath " + error;
            return res;
        }
        const std::string name = nameNode ? scalarText(*nameNode) : std::string{};
        const std::string source = sourceNode ? scalarText(*sourceNode) : std::string{};
        if (name.empty() || source.empty()) continue;
        std::string src = source;
        if (!rule.searchApiConfig.sourceTemplate.empty()) {
            src = replaceAll(rule.searchApiConfig.sourceTemplate, "@source", RuleEngine::urlEncode(source));
        }
        res.hits.push_back(SearchHit{name, std::move(src)});
    }
    return res;
}

RoadsResult RuleEngine::parseApiRoadsJson(const KazumiRule& rule, const std::string& jsonText,
                                          const std::string& source) {
    RoadsResult res;
    const auto& cfg = rule.chapterApiConfig;
    json doc;
    try {
        doc = json::parse(jsonText);
    } catch (const std::exception& e) {
        res.error = std::string("API 章节响应不是有效 JSON: ") + e.what();
        return res;
    }
    std::map<std::string, std::string> rootVars{{"source", source}};
    for (const auto& [name, path] : cfg.variables) {
        const json* value = nullptr;
        std::string error;
        if (!readJsonPathFirst(doc, path, value, error)) {
            res.error = "章节变量 " + name + " " + error;
            return res;
        }
        if (!value || value->is_null()) {
            res.error = "章节响应变量 " + name + " 未匹配到值: " + path;
            return res;
        }
        rootVars[name] = scalarText(*value);
    }

    std::string error;
    if (cfg.format == "delimited") {
        const json* namesNode = nullptr;
        const json* episodesNode = nullptr;
        if (!readJsonPathFirst(doc, cfg.roadNamesPath, namesNode, error)) {
            res.error = "章节 roadNamesPath " + error;
            return res;
        }
        if (!readJsonPathFirst(doc, cfg.roadEpisodesPath, episodesNode, error)) {
            res.error = "章节 roadEpisodesPath " + error;
            return res;
        }
        const std::string namesValue = namesNode ? scalarText(*namesNode) : std::string{};
        const std::string episodesValue = episodesNode ? scalarText(*episodesNode) : std::string{};
        if (episodesValue.empty()) return res;
        const auto roadNames = splitLiteral(namesValue, cfg.roadSeparator);
        const auto roadGroups = splitLiteral(episodesValue, cfg.roadSeparator);
        for (size_t ri = 0; ri < roadGroups.size(); ++ri) {
            Road road;
            const auto entries = splitLiteral(roadGroups[ri], cfg.episodeSeparator);
            for (size_t ei = 0; ei < entries.size(); ++ei) {
                const std::string entry = trim(entries[ei]);
                if (entry.empty()) continue;
                const size_t pos = entry.find(cfg.fieldSeparator);
                if (pos == std::string::npos) continue;
                const std::string name = trim(entry.substr(0, pos));
                const std::string rawUrl = trim(entry.substr(pos + cfg.fieldSeparator.size()));
                std::string pageUrl;
                if (!resolveEpisodePageUrl(rule, cfg, rootVars, rawUrl, static_cast<int>(ri),
                                           static_cast<int>(ei), pageUrl, error)) {
                    res.error = error;
                    return res;
                }
                if (pageUrl.empty()) continue;
                EpisodeItem item;
                item.index = static_cast<int>(road.episodes.size()) + 1;
                item.title = name.empty() ? withEpisodeIndex(static_cast<int>(ei) + 1) : name;
                item.playUrl = std::move(pageUrl);
                road.episodes.push_back(std::move(item));
            }
            if (road.episodes.empty()) continue;
            const std::string configuredName = ri < roadNames.size() ? trim(roadNames[ri]) : std::string{};
            road.name = configuredName.empty()
                            ? "播放线路" + std::to_string(res.roads.size() + 1)
                            : configuredName;
            normalizeEpisodeOrder(road.episodes);
            res.roads.push_back(std::move(road));
        }
        return res;
    }

    const bool hasRoads = !trim(cfg.roadsPath).empty();
    std::vector<const json*> roadNodes;
    if (hasRoads) {
        if (!readJsonPath(doc, cfg.roadsPath, roadNodes, &error)) {
            res.error = "章节 roadsPath " + error;
            return res;
        }
    } else {
        roadNodes.push_back(&doc);
    }
    for (size_t ri = 0; ri < roadNodes.size(); ++ri) {
        const json* roadNode = roadNodes[ri];
        if (!roadNode) continue;
        std::string roadName;
        if (hasRoads && !trim(cfg.roadNamePath).empty()) {
            const json* nameNode = nullptr;
            if (!readJsonPathFirst(*roadNode, cfg.roadNamePath, nameNode, error)) {
                res.error = "章节 roadNamePath " + error;
                return res;
            }
            roadName = nameNode ? scalarText(*nameNode) : std::string{};
        }
        std::vector<const json*> episodeNodes;
        if (!readJsonPath(*roadNode, cfg.episodesPath, episodeNodes, &error)) {
            res.error = "章节 episodesPath " + error;
            return res;
        }
        Road road;
        for (size_t ei = 0; ei < episodeNodes.size(); ++ei) {
            const json* episodeNode = episodeNodes[ei];
            if (!episodeNode) continue;
            const json* episodeNameNode = nullptr;
            const json* urlNode = nullptr;
            if (!readJsonPathFirst(*episodeNode, cfg.episodeNamePath, episodeNameNode, error)) {
                res.error = "章节 episodeNamePath " + error;
                return res;
            }
            std::string rawUrl;
            if (!trim(cfg.episodeUrlPath).empty()) {
                if (!readJsonPathFirst(*episodeNode, cfg.episodeUrlPath, urlNode, error)) {
                    res.error = "章节 episodeUrlPath " + error;
                    return res;
                }
                rawUrl = urlNode ? scalarText(*urlNode) : std::string{};
            }
            std::string pageUrl;
            if (!resolveEpisodePageUrl(rule, cfg, rootVars, rawUrl, static_cast<int>(ri),
                                       static_cast<int>(ei), pageUrl, error)) {
                res.error = error;
                return res;
            }
            if (pageUrl.empty()) continue;
            const std::string episodeName = episodeNameNode ? scalarText(*episodeNameNode) : std::string{};
            EpisodeItem item;
            item.index = static_cast<int>(road.episodes.size()) + 1;
            item.title = episodeName.empty() ? withEpisodeIndex(static_cast<int>(ei) + 1) : episodeName;
            item.playUrl = std::move(pageUrl);
            road.episodes.push_back(std::move(item));
        }
        if (road.episodes.empty()) continue;
        road.name = roadName.empty() ? "播放线路" + std::to_string(res.roads.size() + 1) : roadName;
        normalizeEpisodeOrder(road.episodes);
        res.roads.push_back(std::move(road));
    }
    return res;
}

SearchResult RuleEngine::search(const KazumiRule& rule, const std::string& keyword) {
    if (rule.antiCrawler) {
        SearchResult r;
        r.error = "该规则源需要验证码/浏览器环境，暂不支持";
        return r;
    }
    if (rule.searchMode == "api") {
        std::map<std::string, std::string> vars{{"keyword", keyword}};
        HttpRequest req;
        std::string error;
        if (!buildApiHttpRequest(rule, rule.searchApiConfig.request, vars, req, error)) {
            SearchResult r;
            r.error = "API 搜索请求无效: " + error;
            return r;
        }
        if (timeoutSec_ > 0) req.timeoutSec = timeoutSec_;
        auto resp = http_.send(req);
        if (!resp.ok()) {
            SearchResult r;
            r.error = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
            return r;
        }
        return parseApiSearchJson(rule, resp.body);
    }

    std::string url = replaceAll(rule.searchUrl, "@keyword", urlEncode(keyword));
    HttpRequest req;
    if (rule.usePost) {
        const size_t q = url.find('?');
        if (q != std::string::npos) {
            req.url = url.substr(0, q);
            req.body = url.substr(q + 1);
            req.method = "POST";
            req.headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
        } else {
            req.url = url;
        }
    } else {
        req.url = url;
    }
    if (!rule.userAgent.empty()) req.headers.emplace_back("User-Agent", rule.userAgent);
    if (timeoutSec_ > 0) req.timeoutSec = timeoutSec_;
    auto resp = http_.send(req);
    if (!resp.ok()) {
        SearchResult r;
        r.error = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return r;
    }
    return parseSearchHtml(rule, resp.body);
}

RoadsResult RuleEngine::fetchRoads(const KazumiRule& rule, const std::string& detailUrl) {
    if (rule.chapterMode == "api") {
        std::map<std::string, std::string> vars{{"source", detailUrl}};
        HttpRequest req;
        std::string error;
        if (!buildApiHttpRequest(rule, rule.chapterApiConfig.request, vars, req, error)) {
            RoadsResult r;
            r.error = "API 章节请求无效: " + error;
            return r;
        }
        if (timeoutSec_ > 0) req.timeoutSec = timeoutSec_;
        auto resp = http_.send(req);
        if (!resp.ok()) {
            RoadsResult r;
            r.error = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
            return r;
        }
        return parseApiRoadsJson(rule, resp.body, detailUrl);
    }
    HttpRequest req;
    req.url = resolveUrl(rule.baseUrl, detailUrl);
    if (!rule.userAgent.empty()) req.headers.emplace_back("User-Agent", rule.userAgent);
    if (timeoutSec_ > 0) req.timeoutSec = timeoutSec_;
    auto resp = http_.send(req);
    if (!resp.ok()) {
        RoadsResult r;
        r.error = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return r;
    }
    return parseRoadsHtml(rule, resp.body);
}

SearchResult RuleEngine::parseSearchHtml(const KazumiRule& rule, const std::string& html) {
    SearchResult res;
    auto doc = parseHtml(html);
    auto containers = evalXPathNodes(doc.get(), rule.searchList);
    for (const DomNode* node : containers) {
        auto names = evalXPathStrings(node, rule.searchName);
        auto hrefs = evalXPathStrings(node, rule.searchResult, true);
        if (names.empty() || hrefs.empty()) continue;
        SearchHit hit;
        hit.title = names.front();
        hit.detailUrl = resolveUrl(rule.baseUrl, hrefs.front());
        res.hits.push_back(std::move(hit));
    }
    return res;
}

RoadsResult RuleEngine::parseRoadsHtml(const KazumiRule& rule, const std::string& html) {
    RoadsResult res;
    auto doc = parseHtml(html);
    auto roadNodes = evalXPathNodes(doc.get(), rule.chapterRoads);
    int roadIdx = 1;
    for (const DomNode* rNode : roadNodes) {
        auto epNodes = evalXPathNodes(rNode, rule.chapterResult);
        Road road;
        road.name = "播放线路" + std::to_string(roadIdx);
        int epIdx = 1;
        for (const DomNode* epNode : epNodes) {
            auto hrefIt = epNode->attrs.find("href");
            if (hrefIt == epNode->attrs.end() || hrefIt->second.empty()) continue;
            EpisodeItem ep;
            ep.index = epIdx;
            ep.title = trim(epNode->textContent());
            if (ep.title.empty()) ep.title = "第" + std::to_string(epIdx) + "集";
            ep.playUrl = resolveUrl(rule.baseUrl, hrefIt->second);
            road.episodes.push_back(std::move(ep));
            ++epIdx;
        }
        if (!road.episodes.empty()) {
            normalizeEpisodeOrder(road.episodes);
            res.roads.push_back(std::move(road));
            ++roadIdx;
        }
    }
    return res;
}

int episodeNumberFromTitle(const std::string& rawTitle) {
    std::string t = trim(rawTitle);
    if (t.size() >= 3 && static_cast<unsigned char>(t[0]) == 0xEF &&
        static_cast<unsigned char>(t[1]) == 0xBB && static_cast<unsigned char>(t[2]) == 0xBF) {
        t.erase(0, 3);
    }
    if (t.empty()) return 0;

    size_t p = 0;
    // "第5集" / "第05话 ..."
    if (t.compare(0, 3, "第") == 0) {
        p = 3;
    } else if (std::isdigit(static_cast<unsigned char>(t[0]))) {
        p = 0;  // Bare number, e.g. DM84's "1".."11".
    } else if (t[0] == 'E' || t[0] == 'e') {
        // ASCII "EP05", "Ep.5", "E05".
        size_t q = 1;
        if (q < t.size() && (t[q] == 'P' || t[q] == 'p')) ++q;
        if (q < t.size() && (t[q] == '.' || t[q] == ':' || t[q] == ' ' || t[q] == '-')) ++q;
        const bool digitAhead = q < t.size() && std::isdigit(static_cast<unsigned char>(t[q]));
        if (!digitAhead) return 0;
        p = q;
    } else {
        return 0;
    }
    while (p < t.size() && std::isspace(static_cast<unsigned char>(t[p]))) ++p;
    const size_t digitsBegin = p;
    long long value = 0;
    while (p < t.size() && std::isdigit(static_cast<unsigned char>(t[p]))) {
        value = value * 10 + (t[p] - '0');
        if (value > 100000) return 0;
        ++p;
    }
    if (p == digitsBegin || value <= 0) return 0;

    const bool hadSpace = p < t.size() && std::isspace(static_cast<unsigned char>(t[p]));
    const std::string rest = trim(t.substr(p));
    if (!rest.empty() && !hadSpace) {
        const bool knownSuffix =
            rest.compare(0, 3, "集") == 0 || rest.compare(0, 3, "话") == 0 ||
            rest.compare(0, 3, "話") == 0 || rest.compare(0, 3, "回") == 0 ||
            rest.compare(0, 3, "期") == 0;
        // Reject titles that merely start with a number plus unrelated text
        // (for example "86-不存在的战区-").
        if (!knownSuffix) return 0;
    }
    return static_cast<int>(value);
}

void normalizeEpisodeOrder(std::vector<EpisodeItem>& episodes) {
    if (episodes.empty()) return;
    std::unordered_set<int> seen;
    std::vector<int> numbers;
    numbers.reserve(episodes.size());
    for (const auto& ep : episodes) {
        const int number = episodeNumberFromTitle(ep.title);
        if (number <= 0 || !seen.insert(number).second) return;
        numbers.push_back(number);
    }
    for (size_t i = 0; i < episodes.size(); ++i) episodes[i].index = numbers[i];
    std::stable_sort(episodes.begin(), episodes.end(),
                     [](const EpisodeItem& a, const EpisodeItem& b) {
                         return a.index < b.index;
                     });
}

}  // namespace kazumi
