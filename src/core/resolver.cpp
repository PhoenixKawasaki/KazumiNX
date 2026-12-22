#include "core/resolver.hpp"

#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>

namespace kazumi {
namespace {

bool isUrlTerminator(char c) {
    return c == '"' || c == '\'' || c == '<' || c == '>' || c == '\\' ||
           std::isspace(static_cast<unsigned char>(c)) != 0;
}

bool isMediaUrl(const std::string& url) {
    std::string lower = url;
    for (char& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return lower.find(".m3u8") != std::string::npos ||
           lower.find(".mp4") != std::string::npos;
}

std::string unescapeSlashes(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '/') {
            out.push_back('/');
            ++i;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

// MacCMS `player_aaaa` may ship the real URL percent-encoded (`encrypt: 1`),
// e.g. "%68%74%74%70%73%3A%2F%2F..." instead of "https://...".
std::string percentDecode(const std::string& s) {
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const int hi = hex(s[i + 1]);
            const int lo = hex(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

// Extract "url" field from common MacCMS/Kazumi source `player_aaaa={...}` block
std::string tryExtractPlayerAaaa(const std::string& html) {
    const size_t pos = html.find("player_aaaa");
    if (pos == std::string::npos) return {};
    const size_t braceStart = html.find('{', pos);
    if (braceStart == std::string::npos) return {};

    // Find matching closing brace (respecting string literals)
    int depth = 0;
    bool inStr = false;
    bool escaped = false;
    size_t braceEnd = std::string::npos;
    for (size_t i = braceStart; i < html.size() && i - braceStart < 16384; ++i) {
        const char c = html[i];
        if (inStr) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                inStr = false;
            }
            continue;
        }
        if (c == '"') {
            inStr = true;
        } else if (c == '{') {
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0) {
                braceEnd = i;
                break;
            }
        }
    }
    if (braceEnd == std::string::npos) return {};

    try {
        auto obj = nlohmann::json::parse(html.substr(braceStart, braceEnd - braceStart + 1));
        if (obj.is_object() && obj.contains("url") && obj["url"].is_string()) {
            const std::string raw = obj["url"].get<std::string>();
            std::string candidate = StaticHtmlResolver::normalizeUrl(raw);
            if (!isMediaUrl(candidate) ||
                (candidate.rfind("http://", 0) != 0 && candidate.rfind("https://", 0) != 0)) {
                std::string decoded = StaticHtmlResolver::normalizeUrl(percentDecode(raw));
                if (isMediaUrl(decoded)) candidate = std::move(decoded);
            }
            if (isMediaUrl(candidate)) return candidate;
        }
    } catch (...) {
        return {};
    }
    return {};
}

// Scan for direct https://, http://, or // media URLs (.m3u8 / .mp4)
std::string tryScanDirectMediaUrl(const std::string& html) {
    const std::string cleaned = unescapeSlashes(html);
    const char* exts[] = {".m3u8", ".mp4"};

    for (const char* ext : exts) {
        size_t searchPos = 0;
        while ((searchPos = cleaned.find(ext, searchPos)) != std::string::npos) {
            size_t start = searchPos;
            while (start > 0 && !isUrlTerminator(cleaned[start - 1])) {
                --start;
            }
            size_t end = searchPos;
            while (end < cleaned.size() && !isUrlTerminator(cleaned[end])) {
                ++end;
            }
            std::string candidate = cleaned.substr(start, end - start);
            if (candidate.rfind("https://", 0) == 0 ||
                candidate.rfind("http://", 0) == 0 ||
                candidate.rfind("//", 0) == 0) {
                return StaticHtmlResolver::normalizeUrl(candidate);
            }
            searchPos = end;
        }
    }
    return {};
}

}  // namespace

StaticHtmlResolver::StaticHtmlResolver(IHttpClient& http) : http_(http) {}

std::string StaticHtmlResolver::normalizeUrl(const std::string& raw) {
    std::string u = unescapeSlashes(raw);
    if (u.rfind("//", 0) == 0) {
        return "https:" + u;
    }
    return u;
}

std::string StaticHtmlResolver::extractMediaUrl(const std::string& html) {
    if (auto u = tryExtractPlayerAaaa(html); !u.empty()) return u;
    if (auto u = tryScanDirectMediaUrl(html); !u.empty()) return u;
    return {};
}

ResolvedStream StaticHtmlResolver::resolve(const std::string& episodeUrl,
                                           const std::string& referer) {
    ResolvedStream out;
    out.resolverName = name();

    if (isMediaUrl(episodeUrl)) {
        out.url = normalizeUrl(episodeUrl);
        if (!referer.empty()) out.headers.emplace_back("Referer", referer);
        return out;
    }

    HttpRequest req;
    req.url = episodeUrl;
    if (!referer.empty()) req.headers.emplace_back("Referer", referer);

    auto resp = http_.send(req);
    if (!resp.ok()) {
        out.error = resp.error.empty()
                        ? ("HTTP " + std::to_string(resp.statusCode))
                        : resp.error;
        return out;
    }

    out.url = extractMediaUrl(resp.body);
    if (out.url.empty()) {
        out.error = "no static m3u8/mp4 found in episode page";
        return out;
    }

    out.headers.emplace_back("Referer", referer.empty() ? episodeUrl : referer);
    return out;
}

void CompositeResolver::add(std::unique_ptr<IVideoSourceResolver> resolver) {
    if (resolver) resolvers_.push_back(std::move(resolver));
}

ResolvedStream CompositeResolver::resolve(const std::string& episodeUrl,
                                          const std::string& referer) {
    std::string lastError = "no resolvers registered";
    for (auto& r : resolvers_) {
        auto res = r->resolve(episodeUrl, referer);
        if (res.ok()) return res;
        lastError = r->name() + ": " + res.error;
    }
    ResolvedStream fail;
    fail.resolverName = name();
    fail.error = lastError;
    return fail;
}

}  // namespace kazumi
