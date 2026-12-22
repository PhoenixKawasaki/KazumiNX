#pragma once

#include <string>
#include <vector>

#include "core/danmaku.hpp"

namespace kazumi {

// One episode row from Animeko's public Bangumi subject endpoint:
// GET https://api.animeko.org/v2/subjects/{bangumiSubjectId}
struct AnimekoEpisodeRef {
    long long episodeId = 0;
    std::string sort;
    std::string ep;
    std::string type;   // MAIN / OP / ED / ...
    std::string title;
};

// Pure parsers shared by the Animeko source and host tests.
bool parseAnimekoSubjectEpisodesJson(const std::string& jsonText,
                                     std::vector<AnimekoEpisodeRef>& out,
                                     std::string* error = nullptr);

// Exact-ID rule: select a type=MAIN row whose ep (fallback: sort) equals the
// requested 1-based episode number. Returns 0 when not found/ambiguous.
long long pickAnimekoMainEpisodeId(const std::vector<AnimekoEpisodeRef>& episodes,
                                   int episode, AnimekoEpisodeRef* picked = nullptr);

// Parse GET /v2/danmaku/episodes/{episodeId}/ani or /dandanplay.
// Pool items are milliseconds + (ANIMEKO|DANDANPLAY|BILIBILI|ACFUN|TUCAO|BAHA).
DanmakuResult parseAnimekoPoolJson(const std::string& jsonText);

}  // namespace kazumi
