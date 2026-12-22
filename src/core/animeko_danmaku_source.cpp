#include "core/animeko_danmaku_source.hpp"

#include <thread>
#include <vector>

namespace kazumi {
namespace {

std::string joinErrors(std::string a, const std::string& b) {
    if (!a.empty()) a += " | ";
    a += b;
    return a;
}

}  // namespace

AnimekoDanmakuSource::AnimekoDanmakuSource() = default;

bool AnimekoDanmakuSource::matchByBgmId(int bgmSubjectId, int episode, DanmakuMatch& out,
                                        std::string* error) {
    if (bgmSubjectId <= 0 || episode <= 0) {
        if (error) *error = "invalid subject/episode";
        return false;
    }
    HttpRequest req;
    req.url = baseUrl_ + "/v2/subjects/" + std::to_string(bgmSubjectId);
    req.timeoutSec = 15;
    req.headers = {{"Accept", "application/json"}};
    auto resp = http_.send(req);
    if (!resp.ok()) {
        if (error) {
            *error = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        }
        return false;
    }
    std::vector<AnimekoEpisodeRef> episodes;
    std::string parseError;
    if (!parseAnimekoSubjectEpisodesJson(resp.body, episodes, &parseError)) {
        if (error) *error = parseError;
        return false;
    }
    AnimekoEpisodeRef picked;
    const long long episodeId = pickAnimekoMainEpisodeId(episodes, episode, &picked);
    if (episodeId <= 0) {
        if (error) {
            *error = "no unique type=MAIN episode " + std::to_string(episode) +
                     " in Ani subject " + std::to_string(bgmSubjectId);
        }
        return false;
    }
    out.episodeId = std::to_string(episodeId);
    out.episodeTitle = picked.title;
    out.animeTitle = "Bangumi #" + std::to_string(bgmSubjectId);
    return true;
}

bool AnimekoDanmakuSource::searchByTitle(const std::string&, int, DanmakuMatch&,
                                         std::string* error) {
    if (error) *error = "Animeko 源仅支持 Bangumi ID 精确匹配";
    return false;
}

DanmakuResult AnimekoDanmakuSource::fetchComments(const DanmakuMatch& match,
                                                  std::string* error) {
    DanmakuResult out;
    std::string errors;
    struct Fetch {
        HttpResponse resp;
    };
    Fetch fetched[2];
    const char* endpoints[] = {"ani", "dandanplay"};
    // The two pools are independent; fetch both at once with separate clients
    // (CurlHttpClient cannot be shared across threads). This removes another
    // sequential round-trip from first-packet latency.
    auto fetch = [&](int i) {
        CurlHttpClient http;
        HttpRequest req;
        req.url = baseUrl_ + "/v2/danmaku/episodes/" + match.episodeId + "/" + endpoints[i];
        req.timeoutSec = 25;
        req.headers = {{"Accept", "application/json"}};
        fetched[i].resp = http.send(req);
    };
    std::thread first(fetch, 0);
    std::thread second(fetch, 1);
    first.join();
    second.join();
    for (int i = 0; i < 2; ++i) {
        const char* endpoint = endpoints[i];
        const auto& resp = fetched[i].resp;
        if (!resp.ok()) {
            errors = joinErrors(std::move(errors),
                                std::string(endpoint) + ": " +
                                    (resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode))
                                                        : resp.error));
            continue;
        }
        DanmakuResult pool = parseAnimekoPoolJson(resp.body);
        if (pool.ok() && !pool.entries.empty()) {
            for (auto& entry : pool.entries) out.entries.push_back(std::move(entry));
        } else {
            errors = joinErrors(std::move(errors),
                                std::string(endpoint) + ": " +
                                    (pool.error.empty() ? "no comments" : pool.error));
        }
    }
    if (out.entries.empty()) {
        out.error = errors.empty() ? "Animeko returned no comments" : errors;
        if (error) *error = out.error;
    }
    return out;
}

}  // namespace kazumi
