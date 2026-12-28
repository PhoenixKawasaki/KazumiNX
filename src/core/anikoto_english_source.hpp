#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/http.hpp"
#include "core/resolver.hpp"
#include "core/rule_engine.hpp"
#include "core/source_selector.hpp"

namespace kazumi {

// AnikotoTV is a native, non-KazumiRules English source. Every accepted
// episode must expose a real soft English caption track, and playback is
// rejected if that track cannot be fetched and validated. Both the sub and
// English-dub server groups are supported; each group is accepted only after
// inspecting the MegaPlay caption list for "English".
struct AnikotoServer {
    std::string type;
    std::string name;
    std::string linkId;
};

struct AnikotoEpisode {
    int number = 0;
    std::string title;
    std::string dataIds;
    bool hasSub = false;
    bool hasDub = false;
};

struct AnikotoSourcePayload {
    std::string videoUrl;
    std::vector<SubtitleTrack> subtitles;
    std::string error;
    [[nodiscard]] bool ok() const { return error.empty() && !videoUrl.empty(); }
};

const char* anikotoEnglishRuleName();
const char* anikotoEnglishDubRuleName();
bool isAnikotoEnglishRule(const KazumiRule& rule);
bool isAnikotoEnglishDubRule(const KazumiRule& rule);
KazumiRule makeAnikotoEnglishRule();
KazumiRule makeAnikotoEnglishDubRule();

// Search -> cross-language/top-result match -> watch page -> episode/server
// lists. With dub=true, only dub server groups are returned. Episode playUrl
// values are en-anikoto:// pseudo URLs resolved later.
RuleQueryResult queryAnikotoEnglishForSubject(IHttpClient& http, std::size_t ruleIndex,
                                               const BangumiItem& item, bool dub = false);

// Resolve a pseudo episode URL to HLS + a verified English VTT URL. Network
// failures and missing English captions are returned as errors, never throws.
ResolvedStream resolveAnikotoEnglishEpisode(IHttpClient& http, const std::string& playUrl);

// Host-testable parsers.
std::vector<SearchHit> parseAnikotoSearchHtml(const std::string& html, const std::string& baseUrl);
std::string parseAnikotoWatchAnimeId(const std::string& html);
std::vector<AnikotoEpisode> parseAnikotoEpisodeHtml(const std::string& html,
                                                    std::string* error = nullptr);
std::vector<AnikotoServer> parseAnikotoServerHtml(const std::string& html);
std::string parseAnikotoEmbedDataId(const std::string& html);
std::string decryptMegaPlayEncryptedSource(const std::string& encoded);
AnikotoSourcePayload parseMegaPlaySourceJson(const std::string& jsonText);

}  // namespace kazumi
