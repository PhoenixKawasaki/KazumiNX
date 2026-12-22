#pragma once

#include <borealis.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "core/bangumi.hpp"
#include "core/rule_engine.hpp"
#include "core/source_selector.hpp"

namespace kazumi {

class DetailActivity : public brls::Activity {
public:
    explicit DetailActivity(BangumiItem item);
    ~DetailActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;

private:
    enum class RuleSlotState { Idle, Searching, Ready, Failed };

    struct RuleSlot {
        RuleSlotState state = RuleSlotState::Idle;
        RuleQueryResult result;
    };

    void renderRuleBar();
    void loadSubjectDetails();
    void loadSubjectCharacters();
    void loadSubjectRelations();
    void loadSubjectComments();
    void loadMoreSubjectComments();
    void renderSubjectComments();
    std::string ruleChipText(size_t index) const;
    void refreshRuleChipStyles();

    // Kazumi/Animeko-like automatic source discovery: query all usable rules in
    // parallel, rank exact title matches first, and pick the best eligible one.
    void startAutoSearch();
    void startSingleRuleQuery(size_t ruleIndex);
    void applyRuleResult(size_t ruleIndex, RuleQueryResult result, bool fromAuto);
    void finalizeAutoSearch();
    bool tryEarlyAutoPick();
    void commitAutoChoice(size_t chosen, bool early);
    void onRuleClicked(size_t index);
    void displayRuleSlot(size_t index);

    void renderRoad(size_t roadIndex);
    void renderEpisodes(size_t roadIndex);
    void playEpisode(const EpisodeItem& ep, const KazumiRule& rule);
    void resolvePlaybackCandidates(const BangumiItem& item,
                                   const std::string& previousStatus,
                                   std::shared_ptr<std::vector<EpisodeResolveCandidate>> plan,
                                   size_t startIndex);

    BangumiItem item_;
    std::vector<KazumiRule> rules_;
    std::vector<RuleSlot> slots_;
    std::vector<Road> roads_;
    size_t currentRuleIndex_ = 0;
    size_t currentRoadIndex_ = 0;
    int episodeRangeStart_ = 0;
    bool episodeListView_ = false;
    size_t autoTotal_ = 0;
    size_t autoDone_ = 0;
    size_t searchGeneration_ = 0;
    bool autoDiscoverySettled_ = false;
    bool manualOverride_ = false;

    brls::Label* favLabel_ = nullptr;
    brls::Label* favIconLabel_ = nullptr;
    brls::Box* favStatusBtn_ = nullptr;
    brls::Label* favStatusLabel_ = nullptr;
    brls::Box* tagsBox_ = nullptr;
    brls::Box* summaryBox_ = nullptr;
    brls::Label* summaryBody_ = nullptr;
    brls::Box* staffBox_ = nullptr;
    brls::Box* charactersBox_ = nullptr;
    brls::Box* relationsBox_ = nullptr;
    brls::Box* commentsBox_ = nullptr;
    std::vector<SubjectComment> commentsItems_;
    int commentsTotal_ = 0;
    bool commentsLoading_ = false;
    bool resolvingEpisode_ = false;
    brls::Label* statusLabel_ = nullptr;
    brls::Box* ruleBar_ = nullptr;
    brls::Box* roadBar_ = nullptr;
    brls::Box* episodesBox_ = nullptr;
    std::vector<brls::Box*> ruleChipBoxes_;
    std::vector<brls::Label*> ruleChipLabels_;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
    std::shared_ptr<std::atomic<bool>> autoCancel_ = std::make_shared<std::atomic<bool>>(true);
};

}  // namespace kazumi
