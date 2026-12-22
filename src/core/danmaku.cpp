#include "core/danmaku.hpp"

#include "core/sha256.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <nlohmann/json.hpp>

namespace kazumi {
namespace {

using nlohmann::json;

bool parsePField(const std::string& p, double& timeOut, int& typeOut,
                 uint32_t& colorOut, std::string& sourceOut) {
    // Format: "<time>,<type>,<colorRgb>,<source>"
    size_t c1 = p.find(',');
    if (c1 == std::string::npos) return false;
    size_t c2 = p.find(',', c1 + 1);
    if (c2 == std::string::npos) return false;
    size_t c3 = p.find(',', c2 + 1);

    try {
        timeOut = std::stod(p.substr(0, c1));
        typeOut = std::stoi(p.substr(c1 + 1, c2 - c1 - 1));
        const std::string colorStr =
            (c3 == std::string::npos) ? p.substr(c2 + 1)
                                      : p.substr(c2 + 1, c3 - c2 - 1);
        colorOut = static_cast<uint32_t>(std::stoul(colorStr)) & 0xFFFFFFu;
        if (c3 != std::string::npos && c3 + 1 < p.size()) {
            sourceOut = p.substr(c3 + 1);
        } else {
            sourceOut.clear();
        }
        return true;
    } catch (...) {
        return false;
    }
}

std::string jsonScalarText(const json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_number_integer()) return std::to_string(value.get<long long>());
    if (value.is_number_unsigned()) return std::to_string(value.get<unsigned long long>());
    return {};
}

}  // namespace

DanmakuApi::DanmakuApi(IHttpClient& http) : http_(http) {}

void DanmakuApi::setCredentials(const std::string& appId, const std::string& appKey) {
    appId_ = appId;
    appKey_ = appKey;
}

void DanmakuApi::setBaseUrl(std::string baseUrl) {
    while (!baseUrl.empty() && baseUrl.back() == '/') baseUrl.pop_back();
    if (!baseUrl.empty()) baseUrl_ = std::move(baseUrl);
}

// 弹弹play 开放 API 签名：base64(sha256(AppId + Timestamp + Path + AppKey))。
// Path 只取 URL 路径部分（不含 query），与上游 Kazumi dandan_credentials 用法一致。
void DanmakuApi::applyAuth(HttpRequest& req, const std::string& path) {
    if (appId_.empty() || appKey_.empty()) return;
    const long long ts = static_cast<long long>(std::time(nullptr));
    const std::string data = appId_ + std::to_string(ts) + path + appKey_;
    req.headers.emplace_back("X-Auth", "1");
    req.headers.emplace_back("X-AppId", appId_);
    req.headers.emplace_back("X-Timestamp", std::to_string(ts));
    req.headers.emplace_back("X-Signature", sha256Base64(data));
}

namespace {

// query 分量的最小百分号编码（UTF-8 透传，保留非保留字符）
std::string urlEncodeQuery(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

}  // namespace

int DanmakuApi::getDanDanIdByBgmId(int bgmSubjectId, std::string* error) {
    if (bgmSubjectId <= 0) {
        if (error) *error = "invalid bgm subject id";
        return 0;
    }
    HttpRequest req;
    const std::string path =
        "/api/v2/bangumi/bgmtv/" + std::to_string(bgmSubjectId);
    req.url = baseUrl_ + path;
    req.headers = {{"Accept", "application/json"}};
    applyAuth(req, path);
    auto resp = http_.send(req);
    if (!resp.ok()) {
        if (error) {
            *error = resp.error.empty()
                         ? ("HTTP " + std::to_string(resp.statusCode))
                         : resp.error;
        }
        return 0;
    }
    return parseDanDanBangumiIdJson(resp.body, error);
}

bool DanmakuApi::searchEpisodes(const std::string& keyword,
                                std::vector<DanDanAnime>& out, std::string* error) {
    if (keyword.empty()) {
        if (error) *error = "empty keyword";
        return false;
    }
    HttpRequest req;
    const std::string path = "/api/v2/search/episodes";
    req.url = baseUrl_ + path + "?anime=" + urlEncodeQuery(keyword) + "&v2=true";
    req.headers = {{"Accept", "application/json"}};
    applyAuth(req, path);
    auto resp = http_.send(req);
    if (!resp.ok()) {
        if (error) {
            *error = resp.error.empty()
                         ? ("HTTP " + std::to_string(resp.statusCode))
                         : resp.error;
        }
        return false;
    }
    return parseSearchEpisodesJson(resp.body, out, error);
}

bool DanmakuApi::searchAnime(const std::string& keyword, std::vector<DanDanAnime>& out,
                             std::string* error) {
    if (keyword.empty()) {
        if (error) *error = "empty keyword";
        return false;
    }
    HttpRequest req;
    req.url = baseUrl_ + "/api/v2/search/anime?keyword=" + urlEncodeQuery(keyword);
    req.headers = {{"Accept", "application/json"}};
    auto resp = http_.send(req);
    if (!resp.ok()) {
        if (error) {
            *error = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode))
                                        : resp.error;
        }
        return false;
    }
    return parseSearchAnimeJson(resp.body, out, error);
}

bool DanmakuApi::fetchEpisodes(int dandanAnimeId, std::vector<DanDanEpisode>& out,
                               std::string* error) {
    if (dandanAnimeId <= 0) {
        if (error) *error = "invalid dandan anime id";
        return false;
    }
    HttpRequest req;
    req.url = baseUrl_ + "/api/v2/bangumi/" + std::to_string(dandanAnimeId);
    req.headers = {{"Accept", "application/json"}};
    auto resp = http_.send(req);
    if (!resp.ok()) {
        if (error) {
            *error = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode))
                                        : resp.error;
        }
        return false;
    }
    return parseBangumiEpisodesJson(resp.body, out, error);
}

DanmakuResult DanmakuApi::fetchComments(int dandanAnimeId, int episode) {
    if (dandanAnimeId <= 0 || episode <= 0) {
        DanmakuResult r;
        r.error = "invalid dandan anime id or episode";
        return r;
    }
    char epBuf[16];
    std::snprintf(epBuf, sizeof(epBuf), "%04d", episode);
    return fetchCommentsByEpisodeId(std::to_string(dandanAnimeId) + epBuf);
}

DanmakuResult DanmakuApi::fetchCommentsByEpisodeId(const std::string& episodeId) {
    HttpRequest req;
    const std::string path = "/api/v2/comment/" + episodeId;
    // chConvert: 0 = leave original script, 1 = Simplified Chinese, 2 = Traditional.
    // The relay's related pool is largely Traditional (Baha); asking the API to
    // convert to Simplified keeps the whole merged pool readable in zh-Hans.
    req.url = baseUrl_ + path + "?withRelated=true&chConvert=1";
    req.headers = {{"Accept", "application/json"}};
    applyAuth(req, path);
    auto resp = http_.send(req);
    if (!resp.ok()) {
        DanmakuResult r;
        r.error = resp.error.empty()
                      ? ("HTTP " + std::to_string(resp.statusCode))
                      : resp.error;
        return r;
    }
    return parseCommentsJson(resp.body);
}

int DanmakuApi::parseDanDanBangumiIdJson(const std::string& jsonText, std::string* error) {
    try {
        auto root = json::parse(jsonText);
        if (root.contains("bangumi") && root["bangumi"].is_object()) {
            const auto& b = root["bangumi"];
            if (b.contains("animeId") && b["animeId"].is_number_integer()) {
                return b["animeId"].get<int>();
            }
        }
        if (error) *error = "dandanplay response missing bangumi.animeId";
        return 0;
    } catch (const std::exception& e) {
        if (error) *error = std::string("dandanplay parse error: ") + e.what();
        return 0;
    }
}

DanmakuResult DanmakuApi::parseCommentsJson(const std::string& jsonText) {
    DanmakuResult res;
    try {
        auto root = json::parse(jsonText);
        auto it = root.find("comments");
        if (it == root.end() || !it->is_array()) {
            res.error = "danmaku json missing comments array";
            return res;
        }
        res.entries.reserve(it->size());
        for (const auto& c : *it) {
            if (!c.is_object()) continue;
            if (!c.contains("m") || !c["m"].is_string()) continue;
            if (!c.contains("p") || !c["p"].is_string()) continue;

            DanmakuEntry e;
            e.message = c["m"].get<std::string>();
            if (e.message.empty()) continue;
            if (!parsePField(c["p"].get<std::string>(), e.time, e.type,
                             e.colorRgb, e.source)) {
                continue;
            }
            res.entries.push_back(std::move(e));
        }
        std::stable_sort(res.entries.begin(), res.entries.end(),
                         [](const DanmakuEntry& a, const DanmakuEntry& b) {
                             return a.time < b.time;
                         });
    } catch (const std::exception& e) {
        res.error = std::string("danmaku parse error: ") + e.what();
    }
    return res;
}

bool DanmakuApi::parseSearchEpisodesJson(const std::string& jsonText,
                                         std::vector<DanDanAnime>& out,
                                         std::string* error) {
    out.clear();
    try {
        auto root = json::parse(jsonText);
        auto list = root.find("animeList");
        if (list == root.end() || !list->is_array()) {
            if (error) *error = "search json missing animeList array";
            return false;
        }
        for (const auto& a : *list) {
            if (!a.is_object()) continue;
            DanDanAnime anime;
            anime.animeId = a.value("animeId", 0);
            anime.type = a.value("type", 0);
            anime.animeTitle = a.value("animeTitle", "");
            auto eps = a.find("episodes");
            if (eps == a.end() || !eps->is_array()) continue;
            for (const auto& e : *eps) {
                if (!e.is_object()) continue;
                DanDanEpisode ep;
                if (e.contains("episodeId")) ep.episodeId = jsonScalarText(e["episodeId"]);
                if (e.contains("episodeTitle")) ep.episodeTitle = jsonScalarText(e["episodeTitle"]);
                if (e.contains("episodeNumber")) ep.episodeNumber = jsonScalarText(e["episodeNumber"]);
                if (!ep.episodeId.empty()) anime.episodes.push_back(std::move(ep));
            }
            if (!anime.episodes.empty()) out.push_back(std::move(anime));
        }
        if (out.empty() && error) *error = "search returned no episodes";
        return !out.empty();
    } catch (const std::exception& e) {
        if (error) *error = std::string("search parse error: ") + e.what();
        return false;
    }
}

bool DanmakuApi::parseSearchAnimeJson(const std::string& jsonText,
                                      std::vector<DanDanAnime>& out, std::string* error) {
    out.clear();
    try {
        auto root = json::parse(jsonText);
        auto list = root.find("animes");
        if (list == root.end() || !list->is_array()) {
            if (error) *error = "search json missing animes array";
            return false;
        }
        for (const auto& a : *list) {
            if (!a.is_object()) continue;
            DanDanAnime anime;
            if (a.contains("animeId")) {
                if (a["animeId"].is_number_integer()) anime.animeId = a["animeId"].get<int>();
                else if (a["animeId"].is_string()) {
                    try { anime.animeId = std::stoi(a["animeId"].get<std::string>()); } catch (...) {}
                }
            }
            if (anime.animeId <= 0) continue;
            anime.animeTitle = a.value("animeTitle", "");
            const std::string type = a.value("type", "");
            anime.type = (type == "tvseries" || type == "tv") ? 2 : 0;
            anime.episodeCount = a.value("episodeCount", 0);
            out.push_back(std::move(anime));
        }
        if (out.empty() && error) *error = "search anime returned no results";
        return !out.empty();
    } catch (const std::exception& e) {
        if (error) *error = std::string("search anime parse error: ") + e.what();
        return false;
    }
}

bool DanmakuApi::parseBangumiEpisodesJson(const std::string& jsonText,
                                          std::vector<DanDanEpisode>& out,
                                          std::string* error) {
    out.clear();
    try {
        auto root = json::parse(jsonText);
        auto bangumi = root.find("bangumi");
        if (bangumi == root.end() || !bangumi->is_object()) {
            if (error) *error = "bangumi json missing bangumi object";
            return false;
        }
        auto eps = bangumi->find("episodes");
        if (eps == bangumi->end() || !eps->is_array()) {
            if (error) *error = "bangumi json missing episodes array";
            return false;
        }
        for (const auto& e : *eps) {
            if (!e.is_object()) continue;
            DanDanEpisode ep;
            if (e.contains("episodeId")) ep.episodeId = jsonScalarText(e["episodeId"]);
            if (e.contains("episodeTitle")) ep.episodeTitle = jsonScalarText(e["episodeTitle"]);
            if (e.contains("episodeNumber")) ep.episodeNumber = jsonScalarText(e["episodeNumber"]);
            if (!ep.episodeId.empty()) out.push_back(std::move(ep));
        }
        if (out.empty() && error) *error = "bangumi has no episodes";
        return !out.empty();
    } catch (const std::exception& e) {
        if (error) *error = std::string("bangumi parse error: ") + e.what();
        return false;
    }
}

}  // namespace kazumi
