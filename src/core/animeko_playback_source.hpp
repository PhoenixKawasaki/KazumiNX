#pragma once

#include <string>
#include <vector>

#include "core/http.hpp"
#include "core/resolver.hpp"
#include "core/source_selector.hpp"

namespace kazumi {

// Two JSON-API media sources shipped by Animeko's default web subscription
// (https://sub.creamycake.org/v1/css1.json, schema v2). We intentionally port
// only these two machine-readable providers; Animeko's 23 CSS/DOM web
// collectors require a browser-like selector engine and are out of scope.
enum class AnimekoProviderKind { XifanNext, AniWatch };

struct AnimekoPlaySource {
    std::string id;
    std::string ruleName;
    AnimekoProviderKind kind;
};

const std::vector<AnimekoPlaySource>& defaultAnimekoPlaySources();
bool isAnimekoRule(const KazumiRule& rule);
const AnimekoPlaySource* findAnimekoSource(const KazumiRule& rule);

// Build a synthetic KazumiRule displayed alongside regular rules. Its
// baseUrl uses the private animeko:// scheme so source selection/fallback and
// preferred-source memory work without changing their on-disk format.
KazumiRule makeAnimekoKazumiRule(const AnimekoPlaySource& source);

// Search -> title match -> roads/episodes. Episode playUrl is a resolved-on-
// demand pseudo URL: animeko://<provider>/episode/<id>[?channel=...].
RuleQueryResult queryAnimekoForSubject(IHttpClient& http, const AnimekoPlaySource& source,
                                       std::size_t ruleIndex, const BangumiItem& item);

// Resolve a pseudo URL through Animeko's JSON-API playback endpoint to a real
// video URL and headers expected by mpv. Never throws.
ResolvedStream resolveAnimekoEpisodeUrl(IHttpClient& http, const std::string& playUrl);

// Host-testable response parsers.
struct AnimekoParsedHit {
    std::string id;
    std::string title;
};
std::vector<AnimekoParsedHit> parseAnimekoSearchHits(AnimekoProviderKind kind,
                                                     const std::string& jsonText,
                                                     std::string* error = nullptr);
std::vector<Road> parseAnimekoRoads(AnimekoProviderKind kind, const std::string& jsonText,
                                    std::string* error = nullptr);
ResolvedStream parseAnimekoVideoResponse(AnimekoProviderKind kind, const std::string& jsonText);

}  // namespace kazumi
