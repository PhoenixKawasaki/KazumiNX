#pragma once

#include "core/animeko_danmaku_parse.hpp"
#include "core/curl_http.hpp"
#include "core/danmaku_source.hpp"

namespace kazumi {

// Animeko multi-origin danmaku provider (no account required for the public
// read endpoints used by the official client):
//   1. GET /v2/subjects/{bgmSubjectId}                     -> exact Ani episodeId
//   2. GET /v2/danmaku/episodes/{episodeId}/ani            -> ANIMEKO pool
//   3. GET /v2/danmaku/episodes/{episodeId}/dandanplay     -> server aggregated pool
// Pool items carry origin (ANIMEKO/DANDANPLAY/BILIBILI/ACFUN/TUCAO/BAHA);
// all origins are retained, then converted to Simplified Chinese by the registry.
// Matching rule follows Animeko: only type=MAIN rows, exact ep/sort number.
class AnimekoDanmakuSource : public IDanmakuSource {
public:
    AnimekoDanmakuSource();

    const char* name() const override { return "Animeko"; }

    bool matchByBgmId(int bgmSubjectId, int episode, DanmakuMatch& out,
                      std::string* error) override;

    bool searchByTitle(const std::string& subjectName, int episode, DanmakuMatch& out,
                       std::string* error) override;

    DanmakuResult fetchComments(const DanmakuMatch& match, std::string* error) override;

private:
    CurlHttpClient http_;
    std::string baseUrl_ = "https://api.animeko.org";
};

}  // namespace kazumi
