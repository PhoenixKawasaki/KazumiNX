#include "core/animeko_playback_source.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <nlohmann/json.hpp>

#include "core/rule_engine.hpp"

namespace kazumi {
namespace {

using json = nlohmann::json;
constexpr const char* kXifanKey = "sb_publishable_OBIVAWACIX6lPXrO98_z24_HcsmalkA";
constexpr const char* kBrowserUa =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

std::string strOf(const json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_number_integer()) return std::to_string(value.get<long long>());
    if (value.is_number_unsigned()) return std::to_string(value.get<unsigned long long>());
    return {};
}

std::string idOf(const json& item) {
    if (!item.is_object()) return {};
    for (const char* key : {"id", "_id", "anime_id", "episode_id"}) {
        if (item.contains(key)) {
            std::string value = strOf(item[key]);
            if (!value.empty()) return value;
        }
    }
    return {};
}

const json* arrayAt(const json& root, std::initializer_list<const char*> path) {
    const json* cur = &root;
    for (const char* key : path) {
        if (!cur->is_object() || !cur->contains(key)) return nullptr;
        cur = &(*cur)[key];
    }
    // Some deployments wrap the RPC result in one additional {"data": ...}.
    if (cur->is_object() && cur->contains("data")) {
        const json& d = (*cur)["data"];
        if (d.is_array() || d.is_object()) cur = &d;
    }
    return cur;
}

bool decodeJson(const std::string& text, json& out, std::string* error) {
    try {
        out = json::parse(text);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("响应不是有效 JSON: ") + e.what();
        return false;
    }
}

bool apiSaysError(const json& root, std::string* error) {
    if (!root.is_object()) return false;
    if (root.contains("code")) {
        const long long code = root["code"].is_number_integer() ? root["code"].get<long long>() : 0;
        if (code != 0 && code != 200) {
            if (error) {
                const std::string message = root.contains("message") && root["message"].is_string()
                                                ? root["message"].get<std::string>()
                                                : "code=" + std::to_string(code);
                *error = message;
            }
            return true;
        }
    }
    if (root.contains("error") && !root["error"].is_null()) {
        if (error) *error = root["error"].is_string() ? root["error"].get<std::string>() : root["error"].dump();
        return true;
    }
    return false;
}

HeaderList xifanHeaders() {
    return {{"apikey", kXifanKey}, {"Authorization", std::string("Bearer ") + kXifanKey},
            {"Origin", "https://next.xifanacg.com"}, {"Accept", "application/json"}};
}

HeaderList aniwatchHeaders() {
    return {{"Cookie", "b=b1"}, {"Referer", "https://www.aniwatch.top/"}, {"User-Agent", kBrowserUa},
            {"Accept", "application/json"}};
}

std::string httpFailure(const HttpResponse& response) {
    if (!response.error.empty()) return response.error;
    if (response.statusCode > 0) return "HTTP " + std::to_string(response.statusCode);
    return "网络无响应";
}

std::string percentDecode(std::string text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') {
            out.push_back(' ');
        } else if (text[i] == '%' && i + 2 < text.size() &&
                   std::isxdigit(static_cast<unsigned char>(text[i + 1])) &&
                   std::isxdigit(static_cast<unsigned char>(text[i + 2]))) {
            auto hex = [](char c) {
                return static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(c))
                                                 ? c - '0'
                                                 : std::tolower(static_cast<unsigned char>(c)) - 'a' + 10);
            };
            out.push_back(static_cast<char>(hex(text[i + 1]) * 16 + hex(text[i + 2])));
            i += 2;
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

std::string pseudoEpisodeUrl(const AnimekoPlaySource& source, const std::string& id,
                             const std::string& channel = {}) {
    std::string url = "animeko://" + source.id + "/episode/" + id;
    if (!channel.empty()) url += "?channel=" + RuleEngine::urlEncode(channel);
    return url;
}

}  // namespace

const std::vector<AnimekoPlaySource>& defaultAnimekoPlaySources() {
    static const std::vector<AnimekoPlaySource> sources = {
        {"xifan-dongman-next", "Animeko·稀饭动漫Next", AnimekoProviderKind::XifanNext},
        {"aniwatch", "Animeko·AniWatch", AnimekoProviderKind::AniWatch},
    };
    return sources;
}

bool isAnimekoRule(const KazumiRule& rule) {
    return rule.baseUrl.rfind("animeko://", 0) == 0;
}

const AnimekoPlaySource* findAnimekoSource(const KazumiRule& rule) {
    if (!isAnimekoRule(rule)) return nullptr;
    const std::string id = rule.baseUrl.substr(10);
    for (const auto& source : defaultAnimekoPlaySources()) {
        if (source.id == id) return &source;
    }
    return nullptr;
}

KazumiRule makeAnimekoKazumiRule(const AnimekoPlaySource& source) {
    KazumiRule rule;
    rule.name = source.ruleName;
    rule.baseUrl = "animeko://" + source.id;
    rule.searchMode = "animeko-json";
    return rule;
}

std::vector<AnimekoParsedHit> parseAnimekoSearchHits(AnimekoProviderKind kind,
                                                     const std::string& jsonText,
                                                     std::string* error) {
    std::vector<AnimekoParsedHit> hits;
    json root;
    if (error) error->clear();
    if (!decodeJson(jsonText, root, error)) return hits;
    if (apiSaysError(root, error)) return hits;
    const json* list = nullptr;
    if (kind == AnimekoProviderKind::AniWatch) {
        list = arrayAt(root, {"data", "list"});
    } else {
        if (root.is_array()) list = &root;
        else if (root.is_object()) {
            for (const char* key : {"data", "items", "results"}) {
                if (root.contains(key)) {
                    if (root[key].is_array()) { list = &root[key]; break; }
                    if (root[key].is_object()) {
                        for (const char* inner : {"data", "items", "results"}) {
                            if (root[key].contains(inner) && root[key][inner].is_array()) {
                                list = &root[key][inner];
                                break;
                            }
                        }
                    }
                }
                if (list) break;
            }
        }
    }
    if (!list || !list->is_array()) {
        if (error) *error = "搜索响应缺少结果列表";
        return hits;
    }
    for (const auto& item : *list) {
        AnimekoParsedHit hit;
        hit.id = idOf(item);
        if (hit.id.empty()) continue;
        for (const char* key : {"title", "name", "name_cn", "nameCN"}) {
            if (item.is_object() && item.contains(key)) {
                hit.title = strOf(item[key]);
                if (!hit.title.empty()) break;
            }
        }
        if (!hit.title.empty()) hits.push_back(std::move(hit));
    }
    return hits;
}

std::vector<Road> parseAnimekoRoads(AnimekoProviderKind kind, const std::string& jsonText,
                                    std::string* error) {
    std::vector<Road> roads;
    json root;
    if (error) error->clear();
    if (!decodeJson(jsonText, root, error)) return roads;
    if (apiSaysError(root, error)) return roads;
    const json* data = &root;
    if (root.is_object() && root.contains("data")) data = &root["data"];
    auto parseEpisodes = [kind, error](const json& list, const std::string& sourceId,
                                       const std::string& channel, Road& road) {
        if (!list.is_array()) return;
        for (const auto& ep : list) {
            if (!ep.is_object()) continue;
            EpisodeItem item;
            item.index = ep.contains("number") && ep["number"].is_number()
                             ? ep["number"].get<int>()
                             : (ep.contains("episode_number") && ep["episode_number"].is_number()
                                    ? ep["episode_number"].get<int>()
                                    : 0);
            item.title = ep.contains("title") && ep["title"].is_string()
                             ? ep["title"].get<std::string>()
                             : "Episode " + std::to_string(item.index);
            const std::string id = idOf(ep);
            if (item.index <= 0 || id.empty()) continue;
            const AnimekoPlaySource* src = nullptr;
            for (const auto& candidate : defaultAnimekoPlaySources()) {
                if (candidate.id == sourceId) src = &candidate;
            }
            if (!src) continue;
            item.playUrl = pseudoEpisodeUrl(*src, id, channel);
            road.episodes.push_back(std::move(item));
        }
        std::stable_sort(road.episodes.begin(), road.episodes.end(),
                         [](const EpisodeItem& a, const EpisodeItem& b) { return a.index < b.index; });
    };
    if (kind == AnimekoProviderKind::AniWatch) {
        if (!data || !data->is_array()) {
            if (error) *error = "剧集响应缺少 data[]";
            return roads;
        }
        Road road;
        road.name = "AniWatch";
        parseEpisodes(*data, "aniwatch", {}, road);
        if (!road.episodes.empty()) roads.push_back(std::move(road));
    } else if (data && data->is_object()) {
        const json* channels = data->contains("sources") && (*data)["sources"].is_array()
                                   ? &(*data)["sources"]
                                   : nullptr;
        if (channels) {
            for (const auto& channel : *channels) {
                if (!channel.is_object()) continue;
                const std::string name = channel.contains("name") ? strOf(channel["name"]) : std::string();
                if (name.empty()) continue;
                Road road;
                road.name = name;
                if (channel.contains("episodes")) {
                    parseEpisodes(channel["episodes"], "xifan-dongman-next", name, road);
                } else if (data->contains("episodes")) {
                    parseEpisodes((*data)["episodes"], "xifan-dongman-next", name, road);
                }
                if (!road.episodes.empty()) roads.push_back(std::move(road));
            }
        } else if (data->contains("episodes") && (*data)["episodes"].is_array()) {
            Road road;
            road.name = "稀饭动漫Next";
            parseEpisodes((*data)["episodes"], "xifan-dongman-next", {}, road);
            if (!road.episodes.empty()) roads.push_back(std::move(road));
        }
    }
    if (roads.empty() && error) *error = "未解析到剧集/线路";
    return roads;
}

RuleQueryResult queryAnimekoForSubject(IHttpClient& http, const AnimekoPlaySource& source,
                                       std::size_t ruleIndex, const BangumiItem& item) {
    RuleQueryResult out;
    out.ruleIndex = ruleIndex;
    out.ruleName = source.ruleName;
    const std::string keyword = !item.nameCn.empty() ? item.nameCn : item.name;
    if (keyword.empty()) {
        out.error = "番剧标题为空";
        return out;
    }
    HttpRequest request;
    request.timeoutSec = 12;
    request.headers = source.kind == AnimekoProviderKind::AniWatch ? aniwatchHeaders() : xifanHeaders();
    std::string searchBody;
    if (source.kind == AnimekoProviderKind::AniWatch) {
        request.method = "GET";
        request.url = "https://www.aniwatch.top/api/animes?q=" + RuleEngine::urlEncode(keyword) +
                      "&page=1&limit=20";
    } else {
        request.method = "POST";
        request.url = "https://api.xifanacg.com/rest/v1/rpc/search_animes";
        request.headers.push_back({"Content-Type", "application/json"});
        searchBody = json{{"search_term", keyword}, {"page_number", 1}, {"items_per_page", 50},
                          {"sort_by", "bangumi_score"}, {"sort_order", "desc"},
                          {"filter_only_published", true}}
                         .dump();
        request.body = searchBody;
    }
    const HttpResponse searchResponse = http.send(request);
    if (!searchResponse.ok()) {
        out.error = "搜索失败：" + httpFailure(searchResponse);
        return out;
    }
    std::string parseError;
    const auto parsedHits = parseAnimekoSearchHits(source.kind, searchResponse.body, &parseError);
    if (parsedHits.empty()) {
        out.error = parseError.empty() ? "未搜索到番剧" : parseError;
        return out;
    }
    std::vector<SearchHit> hits;
    for (const auto& h : parsedHits) hits.push_back({h.title, h.id});
    const HitChoice choice = chooseBestHit(item, hits);
    if (choice.index < 0) {
        out.error = "未搜索到番剧";
        return out;
    }
    out.matchedTitle = parsedHits[static_cast<size_t>(choice.index)].title;
    out.match = choice.match;
    out.match.kind = choice.match.kind;
    if (choice.match.seasonConflict) {
        out.error = "仅找到不同季度/版本：" + out.matchedTitle;
        return out;
    }
    if (choice.match.kind == TitleMatchKind::None) {
        out.error = "未找到标题匹配的结果（最接近：" + out.matchedTitle + "）";
        return out;
    }
    const std::string subjectId = parsedHits[static_cast<size_t>(choice.index)].id;
    HttpRequest detail;
    detail.timeoutSec = 12;
    detail.headers = request.headers;
    if (source.kind == AnimekoProviderKind::AniWatch) {
        detail.method = "GET";
        detail.url = "https://www.aniwatch.top/api/animes/" + subjectId + "/episodes";
    } else {
        detail.method = "POST";
        detail.url = "https://api.xifanacg.com/rest/v1/rpc/get_anime_detail";
        bool numeric = !subjectId.empty() &&
                       std::all_of(subjectId.begin(), subjectId.end(),
                                   [](unsigned char c) { return std::isdigit(c); });
        json payload = {{"p_id", numeric ? json(std::stoll(subjectId)) : json(subjectId)}};
        detail.body = payload.dump();
    }
    const HttpResponse detailResponse = http.send(detail);
    if (!detailResponse.ok()) {
        out.error = "剧集获取失败：" + httpFailure(detailResponse);
        return out;
    }
    std::string roadsError;
    out.roads = parseAnimekoRoads(source.kind, detailResponse.body, &roadsError);
    if (out.roads.empty()) out.error = roadsError.empty() ? "未解析到播放线路" : roadsError;
    return out;
}

ResolvedStream parseAnimekoVideoResponse(AnimekoProviderKind kind, const std::string& jsonText) {
    ResolvedStream out;
    json root;
    if (!decodeJson(jsonText, root, &out.error)) return out;
    if (apiSaysError(root, &out.error)) return out;
    if (kind == AnimekoProviderKind::AniWatch) {
        if (!root.is_object() || !root.contains("data") || !root["data"].is_object()) {
            out.error = "播放响应缺少 data";
            return out;
        }
        out.url = root["data"].contains("video_url") ? strOf(root["data"]["video_url"]) : std::string();
        out.headers = {{"Referer", "https://www.aniwatch.top/"}, {"User-Agent", kBrowserUa}};
    } else {
        const json* candidates = root.is_object() && root.contains("candidates") && root["candidates"].is_array()
                                     ? &root["candidates"]
                                     : nullptr;
        if (!candidates) {
            out.error = "播放响应缺少 candidates[]";
            return out;
        }
        for (const auto& candidate : *candidates) {
            if (!candidate.is_object()) continue;
            if (out.url.empty()) out.url = candidate.contains("url") ? strOf(candidate["url"]) : std::string();
        }
        out.headers = {{"Origin", "https://next.xifanacg.com"}, {"User-Agent", kBrowserUa}};
    }
    if (out.url.empty()) out.error = "播放响应没有视频地址";
    else out.resolverName = "animeko-json-api";
    return out;
}

ResolvedStream resolveAnimekoEpisodeUrl(IHttpClient& http, const std::string& playUrl) {
    ResolvedStream out;
    const std::string prefix = "animeko://";
    if (playUrl.rfind(prefix, 0) != 0) {
        out.error = "不是 Animeko 播放地址";
        return out;
    }
    const std::string rest = playUrl.substr(prefix.size());
    const size_t slash = rest.find('/');
    const std::string sourceId = slash == std::string::npos ? rest : rest.substr(0, slash);
    const AnimekoPlaySource* source = nullptr;
    for (const auto& candidate : defaultAnimekoPlaySources()) {
        if (candidate.id == sourceId) source = &candidate;
    }
    if (!source) {
        out.error = "未知 Animeko 播放源";
        return out;
    }
    const size_t episodePos = rest.find("/episode/");
    if (episodePos == std::string::npos) {
        out.error = "Animeko 剧集地址无效";
        return out;
    }
    std::string tail = rest.substr(episodePos + 9);
    std::string channel;
    const size_t query = tail.find("?channel=");
    if (query != std::string::npos) {
        channel = percentDecode(tail.substr(query + 9));
        tail.resize(query);
    }
    if (tail.empty() || !std::all_of(tail.begin(), tail.end(), [](unsigned char c) { return std::isdigit(c); })) {
        out.error = "Animeko 剧集编号无效";
        return out;
    }
    HttpRequest request;
    request.timeoutSec = 15;
    request.headers = source->kind == AnimekoProviderKind::AniWatch ? aniwatchHeaders() : xifanHeaders();
    if (source->kind == AnimekoProviderKind::AniWatch) {
        request.method = "GET";
        request.url = "https://www.aniwatch.top/api/episodes/" + tail;
    } else {
        request.method = "POST";
        request.url = "https://api.xifanacg.com/functions/v1/issue-web-playback";
        request.headers.push_back({"Content-Type", "application/json"});
        request.body = json{{"action", "fallback"}, {"episode_id", std::stoll(tail)}}.dump();
    }
    const HttpResponse response = http.send(request);
    if (!response.ok()) {
        out.error = "Animeko 取流失败：" + httpFailure(response);
        return out;
    }
    if (source->kind == AnimekoProviderKind::XifanNext && !channel.empty()) {
        // The xifan JSON API returns candidate channels. Follow Animeko's
        // configured fallbackToFirstCandidate=false: use the exact road name.
        json root;
        if (!decodeJson(response.body, root, &out.error)) return out;
        if (apiSaysError(root, &out.error)) return out;
        if (root.is_object() && root.contains("candidates") && root["candidates"].is_array()) {
            for (const auto& candidate : root["candidates"]) {
                if (!candidate.is_object()) continue;
                const std::string name = candidate.contains("source_name") ? strOf(candidate["source_name"]) : "";
                if (name == channel && candidate.contains("url")) {
                    out.url = strOf(candidate["url"]);
                    out.headers = {{"Origin", "https://next.xifanacg.com"}, {"User-Agent", kBrowserUa}};
                    break;
                }
            }
            if (!out.url.empty()) {
                out.resolverName = "animeko-json-api";
                return out;
            }
        }
        out.error = "Animeko 当前线路没有可用候选";
        return out;
    }
    return parseAnimekoVideoResponse(source->kind, response.body);
}

}  // namespace kazumi
