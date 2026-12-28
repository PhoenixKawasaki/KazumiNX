#include "core/anikoto_english_source.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <sstream>

#include "core/tiny_aes.h"
#include "core/i18n.hpp"

namespace kazumi {
namespace {

using json = nlohmann::json;

constexpr const char* kBrowserUa =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) "
    "Chrome/131.0.0.0 Safari/537.36";
constexpr const char* kMirrorBz = "https://anikototv.bz";
constexpr const char* kMirrorTo = "https://anikototv.to";
constexpr const char* kPseudoPrefix = "en-anikoto://";

HeaderList siteHeaders(const std::string& referer) {
    HeaderList headers = {{"User-Agent", kBrowserUa},
                          {"Accept", "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8"}};
    if (!referer.empty()) headers.emplace_back("Referer", referer);
    return headers;
}

HeaderList ajaxHeaders(const std::string& referer) {
    HeaderList headers = siteHeaders(referer);
    headers.emplace_back("X-Requested-With", "XMLHttpRequest");
    return headers;
}

std::string httpGet(IHttpClient& http, const std::string& url, HeaderList headers,
                    int timeoutSec = 18) {
    HttpRequest request;
    request.url = url;
    request.timeoutSec = timeoutSec;
    request.headers = std::move(headers);
    const HttpResponse response = http.send(request);
    if (!response.error.empty()) return {};
    if (response.statusCode < 200 || response.statusCode >= 300) return {};
    return response.body;
}

std::string lower(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::string trim(std::string value) {
    size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return value.substr(begin, end - begin);
}

std::string collapseWhitespace(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    bool pendingSpace = false;
    for (const char c : value) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            pendingSpace = !out.empty();
        } else {
            if (pendingSpace) out.push_back(' ');
            pendingSpace = false;
            out.push_back(c);
        }
    }
    return out;
}

std::string decodeHtmlEntities(std::string value) {
    const struct Entity {
        const char* name;
        const char* replacement;
    } entities[] = {{"amp;", "&"},   {"quot;", "\""}, {"apos;", "'"}, {"#039;", "'"},
                    {"lt;", "<"},    {"gt;", ">"},    {"nbsp;", " "}};
    for (const auto& entity : entities) {
        const std::string needle = std::string("&") + entity.name;
        size_t pos = 0;
        while ((pos = value.find(needle, pos)) != std::string::npos) {
            value.replace(pos, needle.size(), entity.replacement);
            pos += std::string(entity.replacement).size();
        }
    }
    // Numeric entities used by Anikoto titles (&#039;, &#39;, &#x27;).
    size_t pos = 0;
    while ((pos = value.find("&#", pos)) != std::string::npos) {
        const size_t semi = value.find(';', pos + 2);
        if (semi == std::string::npos || semi - pos > 10) break;
        const std::string digits = value.substr(pos + 2, semi - pos - 2);
        char* end = nullptr;
        const int base = !digits.empty() && (digits[0] == 'x' || digits[0] == 'X') ? 16 : 10;
        const char* start = base == 16 ? digits.c_str() + 1 : digits.c_str();
        const unsigned long codepoint = std::strtoul(start, &end, base);
        if (end && *end == '\0' && codepoint > 0 && codepoint <= 0x10FFFF) {
            std::string encoded;
            if (codepoint <= 0x7F) {
                encoded.push_back(static_cast<char>(codepoint));
            } else if (codepoint <= 0x7FF) {
                encoded.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
                encoded.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
            } else if (codepoint <= 0xFFFF) {
                encoded.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
                encoded.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
                encoded.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
            } else {
                encoded.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
                encoded.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
                encoded.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
                encoded.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
            }
            value.replace(pos, semi - pos + 1, encoded);
            pos += encoded.size();
        } else {
            pos += 2;
        }
    }
    return value;
}

std::string stripTags(const std::string& html) {
    std::string out;
    out.reserve(html.size());
    bool inTag = false;
    for (const char c : html) {
        if (c == '<') inTag = true;
        else if (c == '>') inTag = false;
        else if (!inTag) out.push_back(c);
    }
    return collapseWhitespace(decodeHtmlEntities(out));
}

std::string attr(const std::string& tag, const std::string& name) {
    const std::string needle = name + "=";
    size_t pos = 1;
    while ((pos = tag.find(needle, pos)) != std::string::npos) {
        if (pos == 0 || !std::isspace(static_cast<unsigned char>(tag[pos - 1]))) {
            pos += needle.size();
            continue;
        }
        size_t valueStart = pos + needle.size();
        if (valueStart >= tag.size()) return {};
        const char quote = tag[valueStart];
        if (quote != '"' && quote != '\'') return {};
        const size_t end = tag.find(quote, valueStart + 1);
        if (end == std::string::npos) return {};
        return decodeHtmlEntities(tag.substr(valueStart + 1, end - valueStart - 1));
    }
    return {};
}

std::string originOf(const std::string& url) {
    const size_t scheme = url.find("://");
    if (scheme == std::string::npos) return {};
    const size_t path = url.find('/', scheme + 3);
    return path == std::string::npos ? url : url.substr(0, path);
}

std::string percentDecode(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') {
            out.push_back(' ');
        } else if (text[i] == '%' && i + 2 < text.size() &&
                   std::isxdigit(static_cast<unsigned char>(text[i + 1])) &&
                   std::isxdigit(static_cast<unsigned char>(text[i + 2]))) {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                return c - 'A' + 10;
            };
            out.push_back(static_cast<char>((hex(text[i + 1]) << 4) | hex(text[i + 2])));
            i += 2;
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

std::string ajaxResultText(const std::string& jsonText, std::string* error) {
    try {
        const json root = json::parse(jsonText);
        if (root.contains("status")) {
            const int status = root["status"].is_number_integer()
                                   ? root["status"].get<int>()
                                   : (root["status"].is_string()
                                          ? std::atoi(root["status"].get<std::string>().c_str())
                                          : 0);
            if (status != 0 && status != 200) {
                if (error) {
                    *error = uiFormat("站点接口返回状态 {0}", {std::to_string(status)});
                }
                return {};
            }
        }
        if (!root.contains("result") || !root["result"].is_string()) {
            if (error) *error = uiText("站点接口响应缺少 result");
            return {};
        }
        return root["result"].get<std::string>();
    } catch (const std::exception& e) {
        if (error) {
            *error = uiFormat("站点接口响应不是有效 JSON: {0}", {std::string(e.what())});
        }
        return {};
    }
}

std::string pseudoEpisodeUrl(const std::string& origin, const std::string& animeId, int number,
                             const std::string& server, bool dub) {
    std::string url = std::string(kPseudoPrefix) + "episode/" + animeId + "/" +
                      std::to_string(number) + "?server=" + RuleEngine::urlEncode(server) +
                      "&origin=" + RuleEngine::urlEncode(origin);
    if (dub) url += "&type=dub";
    return url;
}

struct PseudoEpisode {
    std::string animeId;
    int number = 0;
    std::string server;
    std::string origin;
    bool dub = false;
};

bool parsePseudoEpisodeUrl(const std::string& url, PseudoEpisode* out) {
    if (url.rfind(kPseudoPrefix, 0) != 0) return false;
    const std::string rest = url.substr(std::string(kPseudoPrefix).size());
    if (rest.rfind("episode/", 0) != 0) return false;
    const size_t query = rest.find('?');
    const std::string path = rest.substr(8, query == std::string::npos ? std::string::npos
                                                                      : query - 8);
    const size_t slash = path.find('/');
    if (slash == std::string::npos) return false;
    out->animeId = path.substr(0, slash);
    out->number = std::atoi(path.substr(slash + 1).c_str());
    if (out->animeId.empty() || out->number <= 0) return false;
    if (query != std::string::npos) {
        std::stringstream ss(rest.substr(query + 1));
        std::string pair;
        while (std::getline(ss, pair, '&')) {
            const size_t eq = pair.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = pair.substr(0, eq);
            const std::string value = percentDecode(pair.substr(eq + 1));
            if (key == "server") out->server = value;
            else if (key == "origin") out->origin = value;
            else if (key == "type") out->dub = value == "dub";
        }
    }
    return true;
}

std::vector<unsigned char> base64UrlDecode(const std::string& encoded) {
    std::vector<unsigned char> out;
    int value = 0;
    int bits = 0;
    auto decode = [](unsigned char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;
    };
    for (const unsigned char c : encoded) {
        if (c == '=') break;
        const int decoded = decode(c);
        if (decoded < 0) continue;
        value = (value << 6) | decoded;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<unsigned char>((value >> bits) & 0xFF));
        }
    }
    return out;
}

std::string extractHashedUrl(const std::string& url) {
    if (url.size() < 3 || url.front() != '#') return url;
    const size_t hash = url.find('#', 1);
    if (hash == std::string::npos) return url;
    const std::string encoded = url.substr(1, hash - 1);
    // Legacy API wrappers use either web-safe or standard base64.
    const auto bytes = base64UrlDecode(encoded);
    if (bytes.empty()) return url;
    return std::string(bytes.begin(), bytes.end());
}

std::string serverEmbedUrl(const std::string& jsonText, std::string* error) {
    try {
        const json root = json::parse(jsonText);
        if (root.contains("status")) {
            const int status = root["status"].is_number_integer()
                                   ? root["status"].get<int>()
                                   : (root["status"].is_string()
                                          ? std::atoi(root["status"].get<std::string>().c_str())
                                          : 0);
            if (status != 0 && status != 200) {
                if (error) {
                    *error = uiFormat("站点接口返回状态 {0}", {std::to_string(status)});
                }
                return {};
            }
        }
        if (!root.contains("result")) return {};
        const json* result = &root["result"];
        std::string text;
        if (result->is_string()) {
            text = result->get<std::string>();
            try {
                const json parsed = json::parse(text);
                if (parsed.is_object() && parsed.contains("url") && parsed["url"].is_string()) {
                    return extractHashedUrl(parsed["url"].get<std::string>());
                }
                if (parsed.is_object() && parsed.contains("url")) return {};
            } catch (const std::exception&) {
                return {};
            }
        } else if (result->is_object()) {
            if (result->contains("url") && (*result)["url"].is_string()) {
                return extractHashedUrl((*result)["url"].get<std::string>());
            }
        }
    } catch (const std::exception& e) {
        if (error) {
            *error = uiFormat("播放服务器响应不是有效 JSON: {0}", {std::string(e.what())});
        }
    }
    return {};
}

}  // namespace

const char* anikotoEnglishRuleName() { return "AnikotoTV · English softsub"; }
const char* anikotoEnglishDubRuleName() { return "AnikotoTV · English dub"; }

bool isAnikotoEnglishRule(const KazumiRule& rule) {
    return rule.baseUrl.rfind(kPseudoPrefix, 0) == 0;
}

bool isAnikotoEnglishDubRule(const KazumiRule& rule) {
    return isAnikotoEnglishRule(rule) && rule.baseUrl.find("type=dub") != std::string::npos;
}

KazumiRule makeAnikotoEnglishRule() {
    KazumiRule rule;
    rule.name = anikotoEnglishRuleName();
    rule.baseUrl = "en-anikoto://catalog";
    rule.searchMode = "english-json";
    return rule;
}

KazumiRule makeAnikotoEnglishDubRule() {
    KazumiRule rule;
    rule.name = anikotoEnglishDubRuleName();
    rule.baseUrl = "en-anikoto://catalog?type=dub";
    rule.searchMode = "english-json";
    return rule;
}

std::vector<SearchHit> parseAnikotoSearchHtml(const std::string& html, const std::string& baseUrl) {
    std::vector<SearchHit> hits;
    size_t pos = 0;
    while ((pos = html.find("<a", pos)) != std::string::npos) {
        const size_t openEnd = html.find('>', pos);
        if (openEnd == std::string::npos) break;
        const std::string tag = html.substr(pos, openEnd - pos + 1);
        const std::string classes = lower(attr(tag, "class"));
        if (classes.find("name") != std::string::npos &&
            classes.find("d-title") != std::string::npos) {
            const std::string href = attr(tag, "href");
            const size_t close = html.find("</a>", openEnd);
            if (!href.empty() && close != std::string::npos) {
                const std::string title = stripTags(html.substr(openEnd + 1, close - openEnd - 1));
                const std::string detail = RuleEngine::resolveUrl(baseUrl + "/", href);
                if (!title.empty() &&
                    std::none_of(hits.begin(), hits.end(), [&](const SearchHit& hit) {
                        return hit.detailUrl == detail;
                    })) {
                    hits.push_back(SearchHit{title, detail});
                }
            }
        }
        pos = openEnd + 1;
    }
    return hits;
}

std::string parseAnikotoWatchAnimeId(const std::string& html) {
    size_t pos = html.find("id=\"watch-main\"");
    if (pos == std::string::npos) pos = html.find("id='watch-main'");
    if (pos == std::string::npos) return {};
    const size_t open = html.rfind('<', pos);
    const size_t close = html.find('>', pos);
    if (open == std::string::npos || close == std::string::npos) return {};
    return attr(html.substr(open, close - open + 1), "data-id");
}

std::vector<AnikotoEpisode> parseAnikotoEpisodeHtml(const std::string& html, std::string* error) {
    std::vector<AnikotoEpisode> episodes;
    size_t pos = 0;
    while ((pos = html.find("<a", pos)) != std::string::npos) {
        const size_t openEnd = html.find('>', pos);
        if (openEnd == std::string::npos) break;
        const std::string tag = html.substr(pos, openEnd - pos + 1);
        const std::string numText = attr(tag, "data-num");
        if (!numText.empty()) {
            AnikotoEpisode episode;
            episode.number = std::atoi(numText.c_str());
            episode.dataIds = attr(tag, "data-ids");
            const std::string subFlag = attr(tag, "data-sub");
            const std::string dubFlag = attr(tag, "data-dub");
            episode.hasSub = subFlag != "0" && !episode.dataIds.empty();
            episode.hasDub = !dubFlag.empty() && dubFlag != "0" && !episode.dataIds.empty();
            const size_t close = html.find("</a>", openEnd);
            if (close != std::string::npos && episode.number > 0) {
                episode.title = stripTags(html.substr(openEnd + 1, close - openEnd - 1));
                const std::string numberPrefix = std::to_string(episode.number);
                if (episode.title.rfind(numberPrefix, 0) == 0) {
                    episode.title = trim(episode.title.substr(numberPrefix.size()));
                }
                if (episode.title.empty()) {
                    episode.title = "Episode " + numberPrefix;
                } else {
                    episode.title = "Episode " + numberPrefix + " · " + episode.title;
                }
                episodes.push_back(std::move(episode));
            }
        }
        pos = openEnd + 1;
    }
    std::sort(episodes.begin(), episodes.end(), [](const AnikotoEpisode& a, const AnikotoEpisode& b) {
        return a.number < b.number;
    });
    episodes.erase(std::unique(episodes.begin(), episodes.end(),
                               [](const AnikotoEpisode& a, const AnikotoEpisode& b) {
                                   return a.number == b.number;
                               }),
                   episodes.end());
    if (episodes.empty() && error) *error = uiText("未解析到 AnikotoTV 剧集");
    return episodes;
}

std::vector<AnikotoServer> parseAnikotoServerHtml(const std::string& html) {
    std::vector<AnikotoServer> servers;
    std::string currentType;
    size_t pos = 0;
    while ((pos = html.find('<', pos)) != std::string::npos) {
        const size_t close = html.find('>', pos);
        if (close == std::string::npos) break;
        const std::string tag = html.substr(pos, close - pos + 1);
        if (tag.rfind("<div", 0) == 0) {
            const std::string type = attr(tag, "data-type");
            if (!type.empty()) currentType = type;
        } else if (tag.rfind("<li", 0) == 0) {
            const std::string linkId = attr(tag, "data-link-id");
            if (!linkId.empty()) {
                const size_t end = html.find("</li>", close);
                if (end != std::string::npos) {
                    AnikotoServer server;
                    server.type = currentType;
                    server.linkId = linkId;
                    server.name = stripTags(html.substr(close + 1, end - close - 1));
                    if (!server.name.empty()) servers.push_back(std::move(server));
                }
            }
        }
        pos = close + 1;
    }
    return servers;
}

std::string parseAnikotoEmbedDataId(const std::string& html) {
    size_t pos = 0;
    while ((pos = html.find("data-id", pos)) != std::string::npos) {
        if (pos > 0 && !std::isspace(static_cast<unsigned char>(html[pos - 1]))) {
            pos += 7;
            continue;
        }
        const size_t open = html.rfind('<', pos);
        const size_t close = html.find('>', pos);
        if (open != std::string::npos && close != std::string::npos) {
            const std::string id = attr(html.substr(open, close - open + 1), "data-id");
            if (!id.empty() &&
                std::all_of(id.begin(), id.end(),
                            [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
                return id;
            }
        }
        pos += 7;
    }
    return {};
}

std::string decryptMegaPlayEncryptedSource(const std::string& encoded) {
    std::vector<unsigned char> cipher = base64UrlDecode(encoded);
    if (cipher.empty() || cipher.size() % AES_BLOCKLEN != 0) return {};
    std::vector<unsigned char> keyBytes(32, 0);
    const char* keyText = "i?LMTAx0Q6,:}50U";
    const char* ivText = "W0;27ToaUpl_P%'c";
    std::copy(keyText, keyText + 16, keyBytes.begin());
    unsigned char iv[AES_BLOCKLEN] = {};
    std::copy(ivText, ivText + 16, iv);
    AES_ctx ctx;
    AES_init_ctx_iv(&ctx, keyBytes.data(), iv);
    AES_CBC_decrypt_buffer(&ctx, cipher.data(), cipher.size());
    const unsigned char pad = cipher.back();
    if (pad == 0 || pad > AES_BLOCKLEN || pad > cipher.size()) return {};
    for (size_t i = cipher.size() - pad; i < cipher.size(); ++i) {
        if (cipher[i] != pad) return {};
    }
    cipher.resize(cipher.size() - pad);
    return std::string(cipher.begin(), cipher.end());
}

AnikotoSourcePayload parseMegaPlaySourceJson(const std::string& jsonText) {
    AnikotoSourcePayload out;
    try {
        const json root = json::parse(jsonText);
        if (root.contains("sources") && root["sources"].is_object() &&
            root["sources"].contains("file") && root["sources"]["file"].is_string()) {
            out.videoUrl = root["sources"]["file"].get<std::string>();
        }
        if (out.videoUrl.empty() && root.contains("enc") && root["enc"].is_string()) {
            const std::string plain = decryptMegaPlayEncryptedSource(root["enc"].get<std::string>());
            if (plain.empty()) {
                out.error = uiText("MegaPlay 播放地址解密失败");
                return out;
            }
            try {
                const json decrypted = json::parse(plain);
                if (decrypted.contains("file") && decrypted["file"].is_string()) {
                    out.videoUrl = decrypted["file"].get<std::string>();
                } else {
                    out.error = uiText("MegaPlay 解密结果缺少 file");
                    return out;
                }
            } catch (const std::exception&) {
                out.error = uiText("MegaPlay 解密结果不是有效 JSON");
                return out;
            }
        }
        if (root.contains("tracks") && root["tracks"].is_array()) {
            for (const auto& track : root["tracks"]) {
                if (!track.is_object()) continue;
                const std::string kind = lower(track.value("kind", std::string()));
                const std::string label = track.value("label", std::string());
                const std::string file = track.value("file", std::string());
                const bool caption = kind == "captions" || kind == "subtitles";
                const bool english = lower(label).rfind("english", 0) == 0;
                if (caption && english && !file.empty()) {
                    SubtitleTrack subtitle;
                    subtitle.url = file;
                    subtitle.label = label;
                    subtitle.language = "en";
                    out.subtitles.push_back(std::move(subtitle));
                }
            }
        }
        if (out.videoUrl.empty()) {
            out.error = uiText("MegaPlay 响应缺少播放地址");
            return out;
        }
        if (out.subtitles.empty()) {
            out.error = uiText("本集没有英语软字幕，未开始播放");
        }
    } catch (const std::exception& e) {
        out.error = uiFormat("MegaPlay 响应不是有效 JSON: {0}", {std::string(e.what())});
    }
    return out;
}

RuleQueryResult queryAnikotoEnglishForSubject(IHttpClient& http, std::size_t ruleIndex,
                                               const BangumiItem& item, bool dub) {
    RuleQueryResult out;
    out.ruleIndex = ruleIndex;
    out.ruleName = dub ? anikotoEnglishDubRuleName() : anikotoEnglishRuleName();
    const std::vector<std::string> keywords = {item.name, item.nameCn, item.displayName()};
    std::vector<SearchHit> hits;
    std::string lastError = uiText("AnikotoTV 搜索失败");
    for (const auto& keyword : keywords) {
        if (keyword.empty()) continue;
        for (const char* mirror : {kMirrorBz, kMirrorTo}) {
            const std::string html =
                httpGet(http, std::string(mirror) + "/search?keyword=" +
                                 RuleEngine::urlEncode(keyword),
                        siteHeaders(std::string(mirror) + "/"));
            if (html.empty()) {
                lastError = uiText("AnikotoTV 搜索请求失败");
                continue;
            }
            hits = parseAnikotoSearchHtml(html, mirror);
            if (!hits.empty()) {
                break;
            }
        }
        if (!hits.empty()) break;
    }
    if (hits.empty()) {
        out.error = lastError + " (" + uiText("未搜索到番剧") + ")";
        return out;
    }

    const std::vector<std::string> titles = {item.displayName(), item.name, item.nameCn};
    HitChoice choice = chooseBestHit(titles, hits);
    if (choice.index < 0 || choice.match.kind == TitleMatchKind::None) {
        if (choice.index < 0) choice.index = 0;
        choice.match.score = 72;
        choice.match.kind = TitleMatchKind::Fuzzy;
        choice.match.seasonConflict = false;
    }
    const SearchHit& hit = hits[static_cast<std::size_t>(choice.index)];
    out.matchedTitle = hit.title;
    out.match = choice.match;

    const std::string detailUrl = hit.detailUrl;
    const std::string origin = originOf(detailUrl);
    if (origin.empty()) {
        out.error = uiText("AnikotoTV 详情地址无效");
        return out;
    }
    const std::string watch = httpGet(http, detailUrl, siteHeaders(origin + "/"));
    const std::string animeId = parseAnikotoWatchAnimeId(watch);
    if (animeId.empty()) {
        out.error = uiText("AnikotoTV 详情页缺少作品 ID");
        return out;
    }
    std::string episodesError;
    const std::string episodeJson =
        httpGet(http, origin + "/ajax/episode/list/" + animeId,
                ajaxHeaders(detailUrl), 20);
    const std::string episodeHtml = ajaxResultText(episodeJson, &episodesError);
    if (episodeHtml.empty()) {
        out.error = uiFormat("AnikotoTV 剧集获取失败：{0}", {episodesError});
        return out;
    }
    const auto episodes = parseAnikotoEpisodeHtml(episodeHtml, &episodesError);
    if (episodes.empty()) {
        out.error = episodesError.empty() ? uiText("AnikotoTV 未解析到剧集") : episodesError;
        return out;
    }
    const auto firstEpisode = std::find_if(episodes.begin(), episodes.end(),
                                           [dub](const AnikotoEpisode& ep) {
                                               return dub ? ep.hasDub : ep.hasSub;
                                           });
    if (firstEpisode == episodes.end()) {
        out.error = uiText(dub ? "AnikotoTV 没有 dub 线路" : "AnikotoTV 没有 sub 线路");
        return out;
    }
    const std::string serverJson =
        httpGet(http, origin + "/ajax/server/list?servers=" +
                           RuleEngine::urlEncode(firstEpisode->dataIds),
                ajaxHeaders(detailUrl), 20);
    std::string serverError;
    const std::string serverHtml = ajaxResultText(serverJson, &serverError);
    if (serverHtml.empty()) {
        out.error = uiFormat("AnikotoTV 线路获取失败：{0}", {serverError});
        return out;
    }
    const auto servers = parseAnikotoServerHtml(serverHtml);
    const std::string serverType = dub ? "dub" : "sub";
    std::vector<std::string> serverNames;
    for (const auto& server : servers) {
        if (server.type == serverType &&
            std::find(serverNames.begin(), serverNames.end(), server.name) == serverNames.end()) {
            serverNames.push_back(server.name);
        }
    }
    if (serverNames.empty()) {
        out.error = uiText(dub ? "AnikotoTV 没有可用的 dub 线路"
                               : "AnikotoTV 没有可用的 sub 线路");
        return out;
    }
    for (const auto& name : serverNames) {
        Road road;
        // The explicit "English" prefix makes the source contract visible in
        // the road picker; the caption list is still verified at resolve time.
        road.name = std::string(dub ? "English dub · " : "English · ") + name;
        for (const auto& ep : episodes) {
            if (!(dub ? ep.hasDub : ep.hasSub)) continue;
            EpisodeItem itemEp;
            itemEp.index = ep.number;
            itemEp.title = ep.title;
            itemEp.playUrl = pseudoEpisodeUrl(origin, animeId, ep.number, name, dub);
            road.episodes.push_back(std::move(itemEp));
        }
        if (!road.episodes.empty()) out.roads.push_back(std::move(road));
    }
    return out;
}

ResolvedStream resolveAnikotoEnglishEpisode(IHttpClient& http, const std::string& playUrl) {
    ResolvedStream out;
    PseudoEpisode pseudo;
    if (!parsePseudoEpisodeUrl(playUrl, &pseudo)) {
        out.error = uiText("不是 AnikotoTV 播放地址");
        return out;
    }
    out.resolverName = pseudo.dub ? "anikoto-english-dub" : "anikoto-english";
    const std::string origin = pseudo.origin.empty() ? std::string(kMirrorBz) : pseudo.origin;
    const std::string watchUrl = origin + "/watch/ep-" + std::to_string(pseudo.number);
    std::string episodesError;
    const std::string episodeJson =
        httpGet(http, origin + "/ajax/episode/list/" + pseudo.animeId,
                ajaxHeaders(origin + "/"), 20);
    const std::string episodeHtml = ajaxResultText(episodeJson, &episodesError);
    if (episodeHtml.empty()) {
        out.error = uiFormat("AnikotoTV 剧集获取失败：{0}", {episodesError});
        return out;
    }
    const auto episodes = parseAnikotoEpisodeHtml(episodeHtml, &episodesError);
    const auto episode = std::find_if(episodes.begin(), episodes.end(),
                                      [&](const AnikotoEpisode& ep) {
                                          return ep.number == pseudo.number &&
                                                 (pseudo.dub ? ep.hasDub : ep.hasSub);
                                      });
    if (episode == episodes.end()) {
        out.error = uiText(pseudo.dub ? "AnikotoTV 该集没有英语 dub 线路"
                                      : "AnikotoTV 该集没有英语 sub 线路");
        return out;
    }
    const std::string serverJson =
        httpGet(http, origin + "/ajax/server/list?servers=" +
                           RuleEngine::urlEncode(episode->dataIds),
                ajaxHeaders(origin + "/"), 20);
    std::string serverError;
    const std::string serverHtml = ajaxResultText(serverJson, &serverError);
    if (serverHtml.empty()) {
        out.error = uiFormat("AnikotoTV 线路获取失败：{0}", {serverError});
        return out;
    }
    const auto servers = parseAnikotoServerHtml(serverHtml);
    const std::string serverType = pseudo.dub ? "dub" : "sub";
    auto server = std::find_if(servers.begin(), servers.end(), [&](const AnikotoServer& entry) {
        return entry.type == serverType && entry.name == pseudo.server;
    });
    if (server == servers.end()) {
        server = std::find_if(servers.begin(), servers.end(), [&](const AnikotoServer& entry) {
            return entry.type == serverType;
        });
    }
    if (server == servers.end()) {
        out.error = uiText(pseudo.dub ? "AnikotoTV 没有可用的英语 dub 服务器"
                                      : "AnikotoTV 没有可用的英语 sub 服务器");
        return out;
    }
    const std::string serverResponse =
        httpGet(http, origin + "/ajax/server?get=" + RuleEngine::urlEncode(server->linkId),
                ajaxHeaders(watchUrl), 20);
    std::string serverResolveError;
    const std::string embedUrl = serverEmbedUrl(serverResponse, &serverResolveError);
    if (embedUrl.empty()) {
        out.error = uiFormat("AnikotoTV 播放服务器解析失败：{0}", {serverResolveError});
        return out;
    }
    const std::string embedOrigin = originOf(embedUrl);
    if (embedOrigin.empty()) {
        out.error = uiText("AnikotoTV 播放服务器地址无效");
        return out;
    }
    const std::string embedHtml = httpGet(http, embedUrl, siteHeaders(embedOrigin + "/"));
    const std::string dataId = parseAnikotoEmbedDataId(embedHtml);
    if (dataId.empty()) {
        out.error = uiText("MegaPlay 嵌入页缺少 data-id");
        return out;
    }
    HeaderList sourceHeaders = siteHeaders(embedUrl);
    sourceHeaders.emplace_back("X-Requested-With", "XMLHttpRequest");
    const std::string sourceJson =
        httpGet(http, embedOrigin + "/stream/getSources?id=" + dataId, std::move(sourceHeaders), 20);
    if (sourceJson.empty()) {
        out.error = uiText("MegaPlay 播放源请求失败");
        return out;
    }
    const AnikotoSourcePayload payload = parseMegaPlaySourceJson(sourceJson);
    if (!payload.ok()) {
        out.error = payload.error;
        return out;
    }
    out.url = payload.videoUrl;
    out.subtitles = payload.subtitles;
    out.headers = {{"Referer", embedOrigin + "/"}, {"Origin", embedOrigin},
                   {"User-Agent", kBrowserUa}};
    return out;
}

}  // namespace kazumi
