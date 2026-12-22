#include "core/dandanplay_source.hpp"

#include <cstdio>
#include <fstream>
#include <string>

#include "core/source_selector.hpp"

namespace kazumi {
namespace {

#if defined(__SWITCH__)
std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ')) s.pop_back();
    size_t p = 0;
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
    s = s.substr(p);
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
        static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) {
        s.erase(0, 3);
    }
    return s;
}

// 读取 sdmc:/switch/KazumiNX/dandanplay.txt：第 1 行 AppId，第 2 行 AppKey。
void loadCredentialsFromSdmc(DanmakuApi& api) {
    std::FILE* f = std::fopen("sdmc:/switch/KazumiNX/dandanplay.txt", "rb");
    if (!f) return;
    std::string appId, appKey;
    char buf[256];
    bool first = true;
    while (std::fgets(buf, sizeof(buf), f)) {
        std::string line = trim(buf);
        if (line.empty() || line[0] == '#') continue;
        if (first) {
            appId = line;
            first = false;
        } else {
            appKey = line;
            break;
        }
    }
    std::fclose(f);
    if (!appId.empty() && !appKey.empty()) api.setCredentials(appId, appKey);
}
#endif

std::string defaultMirrorBaseUrl() {
#if defined(__SWITCH__)
    std::ifstream f("sdmc:/switch/KazumiNX/danmaku_api.txt");
    std::string line;
    if (f.is_open() && std::getline(f, line)) {
        line = trim(line);
        if (line.rfind("http://", 0) == 0 || line.rfind("https://", 0) == 0) return line;
    }
#endif
    return "https://danmaku-api.152468.xyz";
}

const DanDanEpisode* pickMirrorEpisode(const std::vector<DanDanEpisode>& episodes,
                                       int episode) {
    if (episode <= 0) return nullptr;
    // danmu_api 会把分割季的集号接着前季编（如第二季第一集 episodeNumber=29），
    // 所以按“正片集号出现顺序”取第 episode 个，而不是要求集号 == episode。
    std::vector<const DanDanEpisode*> numbered;
    for (const auto& ep : episodes) {
        if (ep.episodeNumber.empty()) continue;
        bool digits = true;
        for (char c : ep.episodeNumber) {
            if (c < '0' || c > '9') { digits = false; break; }
        }
        if (!digits) continue;
        try {
            if (std::stoi(ep.episodeNumber) > 0) numbered.push_back(&ep);
        } catch (...) {
        }
    }
    if (static_cast<size_t>(episode) <= numbered.size()) return numbered[episode - 1];
    if (static_cast<size_t>(episode) <= episodes.size()) return &episodes[episode - 1];
    return nullptr;
}

}  // namespace

DandanplaySource::DandanplaySource() : api_(http_) {
#if defined(__SWITCH__)
    loadCredentialsFromSdmc(api_);
#endif
}

bool DandanplaySource::matchByBgmId(int bgmSubjectId, int episode, DanmakuMatch& out,
                                    std::string* error) {
    if (!api_.hasCredentials()) {
        if (error) *error = "未配置 dandanplay.txt 凭证";
        return false;
    }
    const int animeId = api_.getDanDanIdByBgmId(bgmSubjectId, error);
    if (animeId <= 0) return false;
    char ep[16];
    std::snprintf(ep, sizeof(ep), "%04d", episode);
    out.episodeId = std::to_string(animeId) + ep;
    out.animeTitle = "Bangumi #" + std::to_string(bgmSubjectId);
    out.episodeTitle.clear();
    return true;
}

bool DandanplaySource::searchByTitle(const std::string& subjectName, int episode,
                                     DanmakuMatch& out, std::string* error) {
    if (!api_.hasCredentials()) {
        if (error) *error = "未配置 dandanplay.txt 凭证";
        return false;
    }
    if (subjectName.empty()) {
        if (error) *error = "empty subject name";
        return false;
    }
    std::vector<DanDanAnime> list;
    if (!api_.searchEpisodes(subjectName, list, error)) return false;

    // 选集数足够的条目；优先 TV 连载（type==2），其次按顺序
    const DanDanAnime* chosen = nullptr;
    for (const auto& a : list) {
        if (a.type == 2 && a.episodes.size() >= static_cast<size_t>(episode)) {
            chosen = &a;
            break;
        }
    }
    if (!chosen) {
        for (const auto& a : list) {
            if (a.episodes.size() >= static_cast<size_t>(episode)) {
                chosen = &a;
                break;
            }
        }
    }
    if (!chosen) {
        if (error) *error = "no search result has episode " + std::to_string(episode);
        return false;
    }
    out.episodeId = chosen->episodes[static_cast<size_t>(episode) - 1].episodeId;
    out.episodeTitle = chosen->episodes[static_cast<size_t>(episode) - 1].episodeTitle;
    out.animeTitle = chosen->animeTitle;
    return true;
}

DanmakuResult DandanplaySource::fetchComments(const DanmakuMatch& match,
                                              std::string* error) {
    DanmakuResult res = api_.fetchCommentsByEpisodeId(match.episodeId);
    if (!res.ok() && error) *error = res.error;
    return res;
}

DandanplayMirrorSource::DandanplayMirrorSource() : api_(http_) {
    api_.setBaseUrl(defaultMirrorBaseUrl());
}

bool DandanplayMirrorSource::matchByBgmId(int bgmSubjectId, int episode, DanmakuMatch& out,
                                          std::string* error) {
    (void)bgmSubjectId;
    (void)episode;
    (void)out;
    if (error) *error = "中转源仅支持标题匹配";
    return false;
}

bool DandanplayMirrorSource::searchByTitle(const std::string& subjectName, int episode,
                                           DanmakuMatch& out, std::string* error) {
    if (subjectName.empty()) {
        if (error) *error = "empty subject name";
        return false;
    }
    std::vector<DanDanAnime> animes;
    if (!api_.searchAnime(subjectName, animes, error)) return false;

    const DanDanAnime* chosen = nullptr;
    TitleMatch best;
    for (const auto& anime : animes) {
        const TitleMatch match = matchAnimeTitle(std::vector<std::string>{subjectName},
                                                 anime.animeTitle);
        if (match.kind == TitleMatchKind::None || match.seasonConflict) continue;
        const bool better =
            !chosen || match.score > best.score ||
            (match.score == best.score && anime.episodeCount > chosen->episodeCount);
        if (better) {
            chosen = &anime;
            best = match;
        }
    }
    if (!chosen) {
        if (error) *error = "no title-matching anime in mirror results";
        return false;
    }

    std::vector<DanDanEpisode> episodes;
    if (!api_.fetchEpisodes(chosen->animeId, episodes, error)) return false;
    const DanDanEpisode* picked = pickMirrorEpisode(episodes, episode);
    if (!picked) {
        if (error) *error = "mirror anime has no episode " + std::to_string(episode);
        return false;
    }
    out.episodeId = picked->episodeId;
    out.episodeTitle = picked->episodeTitle;
    out.animeTitle = chosen->animeTitle;
    return true;
}

DanmakuResult DandanplayMirrorSource::fetchComments(const DanmakuMatch& match,
                                                    std::string* error) {
    DanmakuResult res = api_.fetchCommentsByEpisodeId(match.episodeId);
    if (!res.ok() && error) *error = res.error;
    return res;
}

}  // namespace kazumi
