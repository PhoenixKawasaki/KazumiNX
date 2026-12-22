#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/bangumi.hpp"
#include "core/rule_engine.hpp"

namespace kazumi {

enum class TitleMatchKind { None, Fuzzy, Exact };

struct TitleMatch {
    int score = 0;  // 0..100
    TitleMatchKind kind = TitleMatchKind::None;
    // Different season/part/OVA/movie than any query title. Never auto-pick
    // such a hit: playing 第二季 for a 第一季 request is worse than no source.
    bool seasonConflict = false;
};

// Punctuation/space-insensitive, full-width-tolerant, lowercase ASCII title
// normalization. Also folds 第一季..第十季 to 第1季..第10季.
std::string normalizeTitleForMatch(const std::string& title);

TitleMatch matchAnimeTitle(const std::vector<std::string>& queryTitles,
                           const std::string& candidateTitle);
TitleMatch matchAnimeTitle(const BangumiItem& item, const std::string& candidateTitle);

struct HitChoice {
    int index = -1;  // best-scoring hit, even when not usable
    TitleMatch match;
};

HitChoice chooseBestHit(const std::vector<std::string>& queryTitles,
                        const std::vector<SearchHit>& hits);
HitChoice chooseBestHit(const BangumiItem& item, const std::vector<SearchHit>& hits);

// One Kazumi rule's complete outcome for a Bangumi subject.
struct RuleQueryResult {
    std::size_t ruleIndex = 0;
    std::string ruleName;
    std::string matchedTitle;
    TitleMatch match;
    std::vector<Road> roads;
    std::string error;
    // Set for dynamic-player-only rules (for example DM84). They are useful
    // for episode metadata, but are never auto-selected or sent to the static
    // resolver plan.
    bool staticUnsupported = false;

    [[nodiscard]] bool ok() const { return error.empty() && !roads.empty(); }
};

// Search -> pick the best title hit -> fetch roads. Never throws; all failures
// come back in RuleQueryResult::error with a user-readable reason.
RuleQueryResult queryRuleForSubject(RuleEngine& engine, const KazumiRule& rule,
                                    std::size_t ruleIndex, const BangumiItem& item);

// Eligible results only, best first: exact before fuzzy, higher score first,
// then original rule order (stable tie-break).
std::vector<std::size_t> rankEligibleRules(const std::vector<RuleQueryResult>& results);

// `preferredRuleName` is the per-subject remembered source (manual choice,
// Animeko-like). If it produced an eligible result it wins; otherwise the
// best-ranked eligible rule is chosen. Returns results.size() when none match.
std::size_t chooseAutoSource(const std::vector<RuleQueryResult>& results,
                             const std::string& preferredRuleName);

// Map raw transport/parser errors to short user-facing copy. Raw details stay
// in the application log; the UI should never print "TCP timeout" / stack text.
std::string friendlySourceError(const std::string& rawError);

// One concrete play-page resolution attempt (Animeko-like source fallback).
struct EpisodeResolveCandidate {
    std::size_t ruleIndex = 0;
    std::string ruleName;
    std::string baseUrl;
    std::string playUrl;
    std::string episodeTitle;
    int episodeIndex = 0;
};

// Build the ordered resolve plan for an episode:
//   current road/episode -> other roads of the same rule at the same episode
//   ordinal -> other eligible rules in rank order (each road at that ordinal).
// Duplicate play URLs are dropped; `maxCandidates` caps the total attempts.
std::vector<EpisodeResolveCandidate> buildEpisodeFallbackPlan(
    const std::vector<KazumiRule>& rules, const std::vector<RuleQueryResult>& results,
    std::size_t currentRuleIndex, const EpisodeItem& currentEpisode,
    std::size_t maxCandidates = 8);

}  // namespace kazumi
