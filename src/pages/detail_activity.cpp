#include "pages/detail_activity.hpp"

#include <algorithm>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <memory>
#include <sstream>
#include <thread>

#include "core/curl_http.hpp"
#include "core/bangumi_sync.hpp"
#include "core/ech_http_client.hpp"
#include "core/animeko_playback_source.hpp"
#include "core/anikoto_english_source.hpp"
#include "core/resolver.hpp"
#include "core/store.hpp"
#include "core/subtitle_cache.hpp"
#include "core/i18n.hpp"
#include "core/ui_layout.hpp"
#include "core/ui_icons.hpp"
#include "core/ui_material.hpp"
#include "core/ui_typography.hpp"
#include "core/worker.hpp"
#include "pages/player_activity.hpp"
#include "view/image_loader.hpp"
#include "view/icon_label.hpp"
#include "view/theme.hpp"
#include "view/touch.hpp"
#include "view/localized_label.hpp"

namespace kazumi {
namespace {

constexpr size_t kAutoSearchWorkers = 4;
constexpr int kAutoSearchTimeoutSec = 8;

const char* favoriteStatusName(int status) {
    static const char* kNames[] = {"想看", "在看", "看过", "搁置", "抛弃"};
    return kNames[status >= 1 && status <= 5 ? status - 1 : 1];
}

struct AutoSearchContext {
    std::vector<KazumiRule> rules;
    BangumiItem item;
    std::vector<size_t> order;
    std::atomic<size_t> next{0};
    size_t generation = 0;
    std::shared_ptr<std::atomic<bool>> cancel;
};

std::string readFileText(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::vector<KazumiRule> discoverRules() {
    std::vector<KazumiRule> out;
    const std::string dirs[] = {
        "sdmc:/switch/KazumiNX/rules",
        "romfs:/rules",
    };
    for (const auto& dir : dirs) {
        DIR* dp = opendir(dir.c_str());
        if (!dp) continue;
        while (struct dirent* ent = readdir(dp)) {
            std::string name(ent->d_name);
            if (name.size() <= 5 || name.compare(name.size() - 5, 5, ".json") != 0) continue;
            auto text = readFileText(dir + "/" + name);
            if (text.empty()) continue;
            auto parsed = RuleEngine::parseRuleJson(text);
            if (!parsed.ok()) continue;
            bool exists = false;
            for (const auto& existing : out) {
                if (existing.name == parsed.rule.name) {
                    exists = true;
                    break;
                }
            }
            if (!exists) out.push_back(std::move(parsed.rule));
        }
        closedir(dp);
    }
    return out;
}

brls::Box* makeChipButton(const std::string& label, bool active, std::function<void()> onClick,
                          brls::Label** outLabel = nullptr) {
    // Action pills (A4: "重新搜索" / "加载更多评论") intentionally keep the
    // original large size. Option groups use makeOptionChipButton() below.
    auto* btn = new brls::Box();
    btn->setPadding(material::actionChipPaddingV, material::actionChipPaddingH,
                    material::actionChipPaddingV, material::actionChipPaddingH);
    btn->setMarginRight(material::actionChipMarginRight);
    btn->setMarginBottom(material::actionChipMarginBottom);
    btn->setCornerRadius(material::actionChipRadius);
    btn->setHighlightCornerRadius(material::actionChipRadius);
        btn->setBackgroundColor(active ? accentColor() : surfaceRaisedColor());
    btn->setBorderColor(active ? accentColor() : surfaceRaisedColor());
    btn->setBorderThickness(1.0f);
    btn->setFocusable(true);
    btn->setHideHighlightBackground(true);

    auto* t = new LocalizedLabel();
    t->setFontSize(material::actionChipFontSize);
        t->setTextColor(active ? onAccentColor() : primaryTextColor());
    t->setText(label);
    btn->addView(t);
    if (outLabel) *outLabel = t;

    if (onClick) {
        btn->registerClickAction([cb = std::move(onClick)](brls::View*) {
            cb();
            return true;
        });
        enableTouchTap(btn);
    }
    return btn;
}

brls::Box* makeOptionChipButton(const std::string& label, bool active,
                                std::function<void()> onClick,
                                brls::Label** outLabel = nullptr) {
    auto* btn = new brls::Box();
    // Play-source roads and episode buttons match the primary 追番 button.
    btn->setPadding(material::actionChipPaddingV, material::actionChipPaddingH,
                    material::actionChipPaddingV, material::actionChipPaddingH);
    btn->setMarginRight(material::actionChipMarginRight);
    btn->setMarginBottom(material::actionChipMarginBottom);
    btn->setCornerRadius(material::chipRadius);
    btn->setHighlightCornerRadius(material::chipRadius);
        btn->setBackgroundColor(active ? accentColor() : surfaceRaisedColor());
    btn->setBorderColor(active ? accentColor() : surfaceRaisedColor());
    btn->setBorderThickness(1.0f);
    btn->setFocusable(true);
    btn->setHideHighlightBackground(true);

    auto* t = new LocalizedLabel();
    t->setFontSize(typography::kTitleSmall);
        t->setTextColor(active ? onAccentColor() : primaryTextColor());
    t->setText(label);
    btn->addView(t);
    if (outLabel) *outLabel = t;

    if (onClick) {
        btn->registerClickAction([cb = std::move(onClick)](brls::View*) {
            cb();
            return true;
        });
        enableTouchTap(btn);
    }
    return btn;
}

}  // namespace

DetailActivity::DetailActivity(BangumiItem item) : item_(std::move(item)) {}

DetailActivity::~DetailActivity() {
    *alive_ = false;
}

brls::View* DetailActivity::createContentView() {
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidthPercentage(100);
    scroll->setHeightPercentage(100);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);
    scroll->registerAction(uiText("切换选集视图"), brls::BUTTON_RSB, [this](brls::View*) {
        episodeListView_ = !episodeListView_;
        brls::Logger::info("Episode view mode {}", episodeListView_ ? "list" : "grid");
        if (statusLabel_) {
            statusLabel_->setText(episodeListView_ ? "选集视图：列表（按 R3 切换）"
                                                   : "选集视图：网格（按 R3 切换）");
        }
        if (currentRoadIndex_ < roads_.size()) renderEpisodes(currentRoadIndex_);
        return true;
    }, true);

    auto* root = new brls::Box();
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(24, 32, 24, 32);

    // Header card: cover + metadata
    auto* header = new brls::Box();
    header->setAxis(brls::Axis::ROW);
    header->setAlignItems(brls::AlignItems::CENTER);
    header->setPadding(20, 22, 20, 22);
    header->setCornerRadius(material::switchCardRadius);
    header->setBackgroundColor(surfaceRaisedColor());
    header->setBorderColor(surfaceRaisedColor());
    header->setBorderThickness(1.0f);

#ifdef KAZUMINX_ENABLE_COVERS
    auto* cover = new CoverImage();
    cover->setWidth(108);
    cover->setHeight(150);
    cover->setCornerRadius(material::switchCoverRadius);
    cover->setScalingType(brls::ImageScalingType::FILL);
    cover->setBackgroundColor(surfaceMutedColor());
    cover->setMarginRight(22);
    header->addView(cover);
    if (!item_.coverUrl.empty()) {
        ImageLoader::instance().load(cover, item_.coverUrl, alive_);
    }
#endif

    auto* metaCol = new brls::Box();
    metaCol->setAxis(brls::Axis::COLUMN);
    metaCol->setGrow(1.0f);

    auto* titleLbl = new LocalizedLabel();
    titleLbl->setFontSize(typography::kDisplaySmall);
    titleLbl->setTextColor(primaryTextColor());
    titleLbl->setText(item_.displayName());
    metaCol->addView(titleLbl);

    std::string metaText =
        "Bangumi #" + std::to_string(item_.id) + uiText(" | 评分 ");
    if (item_.ratingScore > 0.0) {
        char scoreBuf[32];
        std::snprintf(scoreBuf, sizeof(scoreBuf), "%.1f", item_.ratingScore);
        metaText += scoreBuf;
    } else {
        metaText += uiText("暂无评分");
    }
    if (item_.rank > 0) {
        metaText += uiText(" | 排名 #") + std::to_string(item_.rank);
    }
    if (!item_.airDate.empty()) {
        metaText += uiText(" | 首播 ") + item_.airDate;
    }
    auto* subLbl = new LocalizedLabel();
    subLbl->setFontSize(typography::kBodyMedium);
    subLbl->setMarginTop(8);
    subLbl->setTextColor(secondaryTextColor());
    subLbl->setText(metaText);
    metaCol->addView(subLbl);

    tagsBox_ = new brls::Box();
    tagsBox_->setId("detail-tags");
    tagsBox_->setAxis(brls::Axis::COLUMN);
    tagsBox_->setMarginTop(8);
    tagsBox_->setVisibility(brls::Visibility::GONE);
    metaCol->addView(tagsBox_);

    auto* quickRow = new brls::Box();
    quickRow->setAxis(brls::Axis::ROW);
    quickRow->setMarginTop(14);

    // Favorite toggle button
    auto* favBtn = new brls::Box();
    favBtn->setId("fav-toggle");
    favBtn->setAxis(brls::Axis::ROW);
    favBtn->setAlignItems(brls::AlignItems::CENTER);
    favBtn->setPadding(10, 18, 10, 18);
    favBtn->setMarginRight(10);
    favBtn->setMarginBottom(8);
    favBtn->setCornerRadius(material::actionChipRadius);
    favBtn->setHighlightCornerRadius(material::actionChipRadius);
    favBtn->setBackgroundColor(accentColor());
    favBtn->setFocusable(true);
    favBtn->setHideHighlightBackground(true);
    const bool initiallyFav = LocalStore::instance().isFavorite(item_.id);
    favIconLabel_ = new IconLabel(initiallyFav ? icons::kStar : icons::kStarBorder);
    favIconLabel_->setFontSize(typography::kTitleSmall);
    favIconLabel_->setMarginRight(4);
    favIconLabel_->setTextColor(onAccentColor());
    favBtn->addView(favIconLabel_);
    favLabel_ = new LocalizedLabel();
    favLabel_->setFontSize(typography::kTitleSmall);
    favLabel_->setTextColor(onAccentColor());
    favLabel_->setText(initiallyFav ? "已追番" : "加入追番");
    favBtn->addView(favLabel_);
    favBtn->registerClickAction([this](brls::View*) {
        const bool nowFav = LocalStore::instance().toggleFavorite(item_);
        if (favIconLabel_) {
            favIconLabel_->setText(icons::utf8(nowFav ? icons::kStar : icons::kStarBorder));
        }
        if (favLabel_) favLabel_->setText(nowFav ? "已追番" : "加入追番");
        if (favStatusBtn_) favStatusBtn_->setVisibility(nowFav ? brls::Visibility::VISIBLE
                                                               : brls::Visibility::GONE);
        if (favStatusLabel_ && nowFav)
            favStatusLabel_->setText(uiFormat(
                "分类：{0}", {uiText(favoriteStatusName(
                                LocalStore::instance().favoriteStatus(item_.id)))}));
        brls::Logger::info("Detail favorite {}", nowFav ? "on" : "off");
        const std::string token = LocalStore::instance().bangumiAccessToken();
        if (!token.empty()) {
            const int subjectId = item_.id;
            TaskWorker::instance().post([subjectId, nowFav, token]() {
                EchHttpClient http;
                BangumiSyncApi api(http);
                std::string error;
                const bool ok = nowFav ? api.addDoing(subjectId, token, &error)
                                       : api.removeDoing(subjectId, token, &error);
                brls::Logger::info("Bangumi favorite {} subject={} {}", nowFav ? "push" : "remove",
                                   subjectId, ok ? "ok" : error);
            });
        }
        return true;
    });
    enableTouchTap(favBtn);
    quickRow->addView(favBtn);

    favStatusBtn_ = makeOptionChipButton(
        uiFormat("分类：{0}",
                 {uiText(favoriteStatusName(LocalStore::instance().favoriteStatus(item_.id)))}),
        false, [this]() {
            if (!LocalStore::instance().isFavorite(item_.id)) return;
            const int next = LocalStore::instance().favoriteStatus(item_.id) % 5 + 1;
            if (!LocalStore::instance().setFavoriteStatus(item_.id, next)) return;
            if (favStatusLabel_)
                favStatusLabel_->setText(uiFormat("分类：{0}", {uiText(favoriteStatusName(next))}));
            brls::Logger::info("Detail favorite bucket subject={} status={}", item_.id, next);
            const std::string token = LocalStore::instance().bangumiAccessToken();
            if (!token.empty()) {
                const int subjectId = item_.id;
                TaskWorker::instance().post([subjectId, next, token]() {
                    EchHttpClient http;
                    BangumiSyncApi api(http);
                    std::string error;
                    const bool ok = api.addDoing(subjectId, token, &error, next);
                    brls::Logger::info("Bangumi bucket {} subject={} {}", next, subjectId,
                                       ok ? "ok" : error);
                });
            }
        }, &favStatusLabel_);
    favStatusBtn_->setId("fav-status-toggle");
    favStatusBtn_->setVisibility(initiallyFav ? brls::Visibility::VISIBLE
                                               : brls::Visibility::GONE);
    quickRow->addView(favStatusBtn_);

    auto* researchChip = makeChipButton("重新搜索", false, [this]() {
        startAutoSearch();
    });
    researchChip->setId("research");
    quickRow->addView(researchChip);
    metaCol->addView(quickRow);

    header->addView(metaCol);
    root->addView(header);

    // Core playback section right below the header: status, roads, episodes, and sources.
    statusLabel_ = new LocalizedLabel();
    statusLabel_->setFontSize(typography::kBodyLarge);
    statusLabel_->setTextColor(secondaryTextColor());
    statusLabel_->setMarginTop(14);
    statusLabel_->setMarginBottom(10);
    statusLabel_->setText("正在加载 Kazumi 规则源并检索剧集...");
    root->addView(statusLabel_);

    roadBar_ = new brls::Box();
    roadBar_->setAxis(brls::Axis::COLUMN);
    roadBar_->setMarginBottom(8);
    root->addView(roadBar_);

    episodesBox_ = new brls::Box();
    episodesBox_->setAxis(brls::Axis::COLUMN);
    root->addView(episodesBox_);

    auto* ruleHeading = new LocalizedLabel();
    ruleHeading->setFontSize(typography::kTitleSmall);
    ruleHeading->setMarginTop(14);
    ruleHeading->setMarginBottom(8);
    ruleHeading->setTextColor(secondaryTextColor());
    ruleHeading->setText("播放源（点击切换或重试）");
    root->addView(ruleHeading);

    ruleBar_ = new brls::Box();
    // 14 bundled rules do not fit in one row; renderRuleBar wraps them in rows.
    ruleBar_->setAxis(brls::Axis::COLUMN);
    root->addView(ruleBar_);

    // Metadata cards below the playable section so episodes are reachable immediately.
    summaryBox_ = new brls::Box();
    summaryBox_->setAxis(brls::Axis::COLUMN);
    summaryBox_->setPadding(16, 20, 16, 20);
    summaryBox_->setMarginTop(14);
    summaryBox_->setCornerRadius(material::switchCardRadius);
    summaryBox_->setBackgroundColor(surfaceRaisedColor());
    summaryBox_->setBorderColor(surfaceRaisedColor());
    summaryBox_->setBorderThickness(1.0f);
    auto* summaryTitle = new LocalizedLabel();
    summaryTitle->setFontSize(typography::kTitleSmall);
    summaryTitle->setMarginBottom(6);
    summaryTitle->setTextColor(secondaryTextColor());
    summaryTitle->setText("简介");
    summaryBox_->addView(summaryTitle);
    summaryBody_ = new LocalizedLabel();
    summaryBody_->setFontSize(typography::kBodyMedium);
    summaryBody_->setLineHeight(1.35f);
    summaryBody_->setTextColor(primaryTextColor());
    summaryBody_->setText(item_.summary);
    summaryBox_->addView(summaryBody_);
    summaryBox_->setVisibility(item_.summary.empty() ? brls::Visibility::GONE
                                                     : brls::Visibility::VISIBLE);
    root->addView(summaryBox_);

    staffBox_ = new brls::Box();
    staffBox_->setId("detail-infobox");
    staffBox_->setAxis(brls::Axis::COLUMN);
    staffBox_->setPadding(16, 20, 16, 20);
    staffBox_->setMarginTop(14);
    staffBox_->setCornerRadius(material::switchCardRadius);
    staffBox_->setBackgroundColor(surfaceRaisedColor());
    staffBox_->setBorderColor(surfaceRaisedColor());
    staffBox_->setBorderThickness(1.0f);
    staffBox_->setVisibility(brls::Visibility::GONE);
    root->addView(staffBox_);

    charactersBox_ = new brls::Box();
    charactersBox_->setId("detail-characters");
    charactersBox_->setAxis(brls::Axis::COLUMN);
    charactersBox_->setPadding(16, 20, 16, 20);
    charactersBox_->setMarginTop(14);
    charactersBox_->setCornerRadius(material::switchCardRadius);
    charactersBox_->setBackgroundColor(surfaceRaisedColor());
    charactersBox_->setBorderColor(surfaceRaisedColor());
    charactersBox_->setBorderThickness(1.0f);
    charactersBox_->setVisibility(brls::Visibility::GONE);
    root->addView(charactersBox_);

    relationsBox_ = new brls::Box();
    relationsBox_->setId("detail-relations");
    relationsBox_->setAxis(brls::Axis::COLUMN);
    relationsBox_->setPadding(16, 20, 16, 20);
    relationsBox_->setMarginTop(14);
    relationsBox_->setCornerRadius(material::switchCardRadius);
    relationsBox_->setBackgroundColor(surfaceRaisedColor());
    relationsBox_->setBorderColor(surfaceRaisedColor());
    relationsBox_->setBorderThickness(1.0f);
    relationsBox_->setVisibility(brls::Visibility::GONE);
    root->addView(relationsBox_);

    commentsBox_ = new brls::Box();
    commentsBox_->setId("detail-comments");
    commentsBox_->setAxis(brls::Axis::COLUMN);
    commentsBox_->setPadding(16, 20, 16, 20);
    commentsBox_->setMarginTop(14);
    commentsBox_->setCornerRadius(material::switchCardRadius);
    commentsBox_->setBackgroundColor(surfaceRaisedColor());
    commentsBox_->setBorderColor(surfaceRaisedColor());
    commentsBox_->setBorderThickness(1.0f);
    commentsBox_->setVisibility(brls::Visibility::GONE);
    root->addView(commentsBox_);

    scroll->setContentView(root);

    auto* frame = new brls::AppletFrame(scroll);
    frame->setHeaderVisibility(brls::Visibility::GONE);
    frame->setFooterVisibility(brls::Visibility::VISIBLE);
    return frame;
}

void DetailActivity::onContentAvailable() {
    brls::Logger::info("Detail opened subject-{}", item_.id);
    rules_ = discoverRules();
    const bool englishUi = uiLanguage() == UiLanguage::English;
    // In English mode the only automatic/default catalogue is the native
    // English-softsub source; Chinese/Kazumi rules stay available by switching
    // the interface language, so no untranslated source list leaks in.
    if (englishUi) rules_.clear();
    // Animeko's default CSS subscription also publishes two machine-readable
    // JSON-API playback providers. Append them after regular rules so existing
    // rule order/automatic tie-breaking remains unchanged.
    if (!englishUi) {
        for (const auto& source : defaultAnimekoPlaySources()) {
            rules_.push_back(makeAnimekoKazumiRule(source));
        }
    }
    // Native English source: never guesses from a site's English UI or dub
    // label. It resolves sub servers separately and verifies the English
    // captions in MegaPlay's track list before playback.
    rules_.push_back(makeAnikotoEnglishRule());
    slots_.assign(rules_.size(), RuleSlot{});
    for (size_t i = 0; i < slots_.size(); ++i) {
        slots_[i].result.ruleIndex = i;
        slots_[i].result.ruleName = rules_[i].name;
    }
    currentRuleIndex_ = 0;
    renderRuleBar();
    loadSubjectDetails();
    loadSubjectCharacters();
    loadSubjectRelations();
    loadSubjectComments();
    startAutoSearch();
}

void DetailActivity::loadSubjectDetails() {
    auto alive = alive_;
    const int subjectId = item_.id;
    TaskWorker::instance().post([this, alive, subjectId]() {
        if (!*alive) return;
        EchHttpClient http;
        BangumiApi api(http);
        auto res = api.fetchSubjectDetail(subjectId);
        brls::sync([this, alive, subjectId, res = std::move(res)]() mutable {
            if (!*alive || !tagsBox_) return;
            if (!res.ok()) {
                brls::Logger::warning("Detail tags subject-{} failed: {}", subjectId, res.error);
                return;
            }
            if (!res.summary.empty() && summaryBox_ && summaryBody_ && item_.summary.empty()) {
                item_.summary = res.summary;
                summaryBody_->setText(item_.summary);
                summaryBox_->setVisibility(brls::Visibility::VISIBLE);
            }
            tagsBox_->clearViews();
            if (!res.tags.empty()) {
                constexpr size_t kTagColumns = 5;
                constexpr size_t kMaxVisibleTags = 12;
                const size_t shown = std::min(res.tags.size(), kMaxVisibleTags);
                brls::Box* row = nullptr;
                for (size_t i = 0; i < shown; ++i) {
                    if (i % kTagColumns == 0) {
                        row = new brls::Box(brls::Axis::ROW);
                        tagsBox_->addView(row);
                    }
                    auto* pill = new brls::Box();
                    pill->setPadding(4, 10, 4, 10);
                    pill->setMarginRight(6);
                    pill->setMarginBottom(6);
                    pill->setCornerRadius(0.0f);
                    pill->setBackgroundColor(surfaceRaisedColor());
                    pill->setBorderColor(surfaceRaisedColor());
                    pill->setBorderThickness(1.0f);
                    auto* label = new LocalizedLabel();
                    label->setFontSize(typography::kBodySmall);
                    label->setTextColor(primaryTextColor());
                    label->setText(res.tags[i].name);
                    pill->addView(label);
                    row->addView(pill);
                }
                if (res.tags.size() > shown) {
                    auto* more = new LocalizedLabel();
                    more->setFontSize(typography::kBodySmall);
                    more->setTextColor(secondaryTextColor());
                    more->setText("+" + std::to_string(res.tags.size() - shown));
                    row->addView(more);
                }
                tagsBox_->setVisibility(brls::Visibility::VISIBLE);
                brls::Logger::info("Detail tags subject={} loaded {} items",
                                   subjectId, res.tags.size());
            }

            if (staffBox_) {
                static const char* kPriorityFields[] = {
                    "导演", "原作", "脚本", "分镜", "演出", "音乐", "人物设定", "系列构成",
                    "总作画监督", "美术监督", "色彩设计", "作画监督", "机械设定", "摄影监督",
                    "原画", "音响监督", "动画制作", "制作", "出品", "发行", "放送开始",
                    "放送星期", "话数", "其他",
                };
                staffBox_->clearViews();
                auto* heading = new LocalizedLabel();
                heading->setFontSize(typography::kTitleSmall);
                heading->setMarginBottom(8);
                heading->setTextColor(secondaryTextColor());
                heading->setText("制作信息");
                staffBox_->addView(heading);
                size_t shownFields = 0;
                for (const char* wanted : kPriorityFields) {
                    if (shownFields >= 10) break;
                    for (const auto& field : res.infobox) {
                        if (field.key != wanted || field.values.empty()) continue;
                        std::string joined;
                        for (size_t i = 0; i < field.values.size(); ++i) {
                            if (i) joined += " / ";
                            joined += field.values[i];
                        }
                        auto* line = new brls::Box(brls::Axis::ROW);
                        line->setMarginBottom(5);
                        auto* keyLabel = new LocalizedLabel();
                        keyLabel->setFontSize(typography::kLabelMedium);
                        keyLabel->setWidth(108);
                        keyLabel->setTextColor(secondaryTextColor());
                        keyLabel->setText(field.key);
                        auto* valueLabel = new LocalizedLabel();
                        valueLabel->setFontSize(typography::kLabelMedium);
                        valueLabel->setGrow(1.0f);
                        valueLabel->setTextColor(primaryTextColor());
                        valueLabel->setText(joined);
                        line->addView(keyLabel);
                        line->addView(valueLabel);
                        staffBox_->addView(line);
                        ++shownFields;
                    }
                }
                if (shownFields > 0) {
                    staffBox_->setVisibility(brls::Visibility::VISIBLE);
                    brls::Logger::info("Detail infobox subject={} loaded {} fields",
                                       subjectId, shownFields);
                }
            }
        });
    });
}

void DetailActivity::loadSubjectCharacters() {
    auto alive = alive_;
    const int subjectId = item_.id;
    TaskWorker::instance().post([this, alive, subjectId]() {
        if (!*alive) return;
        EchHttpClient http;
        BangumiApi api(http);
        auto res = api.fetchSubjectCharacters(subjectId);
        brls::sync([this, alive, subjectId, res = std::move(res)]() mutable {
            if (!*alive || !charactersBox_) return;
            if (!res.ok()) {
                brls::Logger::warning("Detail characters subject-{} failed: {}",
                                      subjectId, res.error);
                return;
            }
            charactersBox_->clearViews();
            if (res.items.empty()) return;

            auto* heading = new LocalizedLabel();
            heading->setFontSize(typography::kTitleSmall);
            heading->setMarginBottom(8);
            heading->setTextColor(secondaryTextColor());
            heading->setText("角色与声优");
            charactersBox_->addView(heading);

            constexpr size_t kMaxVisibleCharacters = 12;
            const size_t shown = std::min(res.items.size(), kMaxVisibleCharacters);
            for (size_t i = 0; i < shown; ++i) {
                const auto& character = res.items[i];
                auto* card = new brls::Box(brls::Axis::ROW);
                card->setAlignItems(brls::AlignItems::CENTER);
                card->setPadding(8, 10, 8, 10);
                card->setMarginBottom(8);
                card->setCornerRadius(material::switchCardRadius);
                card->setBackgroundColor(surfaceRaisedColor());
                card->setBorderColor(surfaceRaisedColor());
                card->setBorderThickness(1.0f);

#ifdef KAZUMINX_ENABLE_COVERS
                if (!character.imageUrl.empty()) {
                    auto* avatar = new CoverImage();
                    avatar->setWidth(48);
                    avatar->setHeight(64);
                    avatar->setCornerRadius(material::switchCoverRadius);
                    avatar->setMarginRight(12);
                    avatar->setScalingType(brls::ImageScalingType::FILL);
                    avatar->setBackgroundColor(surfaceMutedColor());
                    card->addView(avatar);
                    ImageLoader::instance().load(avatar, character.imageUrl, alive);
                }
#endif

                auto* info = new brls::Box(brls::Axis::COLUMN);
                info->setGrow(1.0f);
                auto* name = new LocalizedLabel();
                name->setFontSize(typography::kBodyLarge);
                name->setTextColor(primaryTextColor());
                name->setText(character.name);
                info->addView(name);

                if (!character.actors.empty()) {
                    std::string actorText = "CV: ";
                    for (size_t a = 0; a < character.actors.size(); ++a) {
                        if (a) actorText += " / ";
                        actorText += character.actors[a];
                    }
                    auto* actor = new LocalizedLabel();
                    actor->setFontSize(typography::kBodySmall);
                    actor->setMarginTop(4);
                    actor->setTextColor(secondaryTextColor());
                    actor->setText(actorText);
                    info->addView(actor);
                }
                card->addView(info);

                if (!character.relation.empty()) {
                    auto* relation = new LocalizedLabel();
                    relation->setFontSize(typography::kBodySmall);
                    relation->setMarginLeft(12);
                    relation->setTextColor(secondaryTextColor());
                    relation->setText(character.relation);
                    card->addView(relation);
                }
                charactersBox_->addView(card);
            }
            if (res.items.size() > shown) {
                auto* more = new LocalizedLabel();
                more->setFontSize(typography::kBodySmall);
                more->setTextColor(secondaryTextColor());
                more->setText("+" + std::to_string(res.items.size() - shown));
                charactersBox_->addView(more);
            }
            charactersBox_->setVisibility(brls::Visibility::VISIBLE);
            brls::Logger::info("Detail characters subject={} loaded {} items",
                               subjectId, res.items.size());
        });
    });
}

void DetailActivity::loadSubjectRelations() {
    auto alive = alive_;
    const int subjectId = item_.id;
    TaskWorker::instance().post([this, alive, subjectId]() {
        if (!*alive) return;
        EchHttpClient http;
        BangumiApi api(http);
        auto res = api.fetchSubjectRelations(subjectId);
        brls::sync([this, alive, subjectId, res = std::move(res)]() mutable {
            if (!*alive || !relationsBox_) return;
            if (!res.ok()) {
                brls::Logger::warning("Detail relations subject-{} failed: {}",
                                      subjectId, res.error);
                return;
            }
            relationsBox_->clearViews();
            if (res.items.empty()) return;

            auto* heading = new LocalizedLabel();
            heading->setFontSize(typography::kTitleSmall);
            heading->setMarginBottom(8);
            heading->setTextColor(secondaryTextColor());
            heading->setText("相关条目");
            relationsBox_->addView(heading);

            constexpr size_t kMaxVisibleRelations = 9;
            const size_t shown = std::min(res.items.size(), kMaxVisibleRelations);
            for (size_t i = 0; i < shown; ++i) {
                const auto& relation = res.items[i];
                // Kazumi exposes related works as individual destinations.
                // Render each one as a flat Metro tile and keep the whole row
                // clickable, instead of a dead multi-line text block.
                auto* tile = new brls::Box(brls::Axis::ROW);
                tile->setId("relation-" + std::to_string(relation.item.id));
                tile->setAlignItems(brls::AlignItems::CENTER);
                tile->setPadding(9, 14, 9, 14);
                tile->setMarginBottom(6);
                tile->setCornerRadius(material::switchCardRadius);
                tile->setHighlightCornerRadius(material::switchCardRadius);
                tile->setBackgroundColor(surfaceRaisedColor());
                tile->setBorderColor(surfaceRaisedColor());
                tile->setBorderThickness(1.0f);
                tile->setFocusable(true);
                tile->setHideHighlightBackground(true);
                auto* kind = new LocalizedLabel();
                kind->setFontSize(typography::kLabelMedium);
                kind->setTextColor(accentColor());
                kind->setMarginRight(12);
                kind->setText(relation.relation);
                tile->addView(kind);
                auto* name = new LocalizedLabel();
                name->setFontSize(typography::kBodyMedium);
                name->setGrow(1.0f);
                name->setSingleLine(true);
                name->setTextColor(primaryTextColor());
                name->setText(relation.item.displayName());
                tile->addView(name);
                auto* chevron = new IconLabel(icons::kChevronRight);
                chevron->setFontSize(22);
                chevron->setMarginLeft(8);
                chevron->setTextColor(secondaryTextColor());
                tile->addView(chevron);
                const BangumiItem related = relation.item;
                tile->registerClickAction([related](brls::View*) {
                    brls::Logger::info("Detail relation tile opened subject={}", related.id);
                    brls::Application::pushActivity(new DetailActivity(related));
                    return true;
                });
                enableTouchTap(tile);
                relationsBox_->addView(tile);
            }
            if (res.items.size() > shown) {
                auto* more = new LocalizedLabel();
                more->setFontSize(typography::kBodySmall);
                more->setTextColor(secondaryTextColor());
                more->setText("+" + std::to_string(res.items.size() - shown));
                relationsBox_->addView(more);
            }
            relationsBox_->setVisibility(brls::Visibility::VISIBLE);
            brls::Logger::info("Detail relations subject={} loaded {} items",
                               subjectId, res.items.size());
        });
    });
}

void DetailActivity::loadSubjectComments() {
    auto alive = alive_;
    const int subjectId = item_.id;
    commentsLoading_ = true;
    TaskWorker::instance().post([this, alive, subjectId]() {
        if (!*alive) return;
        EchHttpClient http;
        BangumiApi api(http);
        auto res = api.fetchSubjectComments(subjectId, 2, 0);
        brls::sync([this, alive, subjectId, res = std::move(res)]() mutable {
            if (!*alive || !commentsBox_) return;
            commentsLoading_ = false;
            if (!res.ok()) {
                brls::Logger::warning("Detail comments subject-{} failed: {}", subjectId,
                                      res.error);
                return;
            }
            commentsItems_ = std::move(res.items);
            commentsTotal_ = res.total;
            renderSubjectComments();
            brls::Logger::info("Detail comments subject={} loaded {} items total={}",
                               subjectId, commentsItems_.size(), commentsTotal_);
        });
    });
}

void DetailActivity::loadMoreSubjectComments() {
    if (commentsLoading_ || commentsItems_.size() >=
                                 static_cast<size_t>(std::max(0, commentsTotal_))) {
        return;
    }
    auto alive = alive_;
    const int subjectId = item_.id;
    const int offset = static_cast<int>(commentsItems_.size());
    commentsLoading_ = true;
    TaskWorker::instance().post([this, alive, subjectId, offset]() {
        if (!*alive) return;
        EchHttpClient http;
        BangumiApi api(http);
        auto res = api.fetchSubjectComments(subjectId, 2, offset);
        brls::sync([this, alive, subjectId, offset, res = std::move(res)]() mutable {
            if (!*alive || !commentsBox_) return;
            commentsLoading_ = false;
            if (!res.ok()) {
                brls::Logger::warning("Detail comments more subject-{} failed: {}", subjectId,
                                      res.error);
                return;
            }
            commentsItems_.insert(commentsItems_.end(), res.items.begin(), res.items.end());
            commentsTotal_ = res.total;
            renderSubjectComments();
            brls::Logger::info("Detail comments more subject={} offset={} loaded {} total={}",
                               subjectId, offset, commentsItems_.size(), commentsTotal_);
        });
    });
}

void DetailActivity::renderSubjectComments() {
    if (!commentsBox_) return;
    brls::View* focus = brls::Application::getCurrentFocus();
    bool insideBox = false;
    for (brls::View* p = focus; p; p = p->getParent()) {
        if (p == commentsBox_) {
            insideBox = true;
            break;
        }
    }
    brls::View* fallback = nullptr;
    if (insideBox && focus) {
        brls::View* root = focus;
        while (root && root->hasParent()) root = root->getParent();
        fallback = root ? root->getView("fav-toggle") : nullptr;
        if (fallback) brls::Application::giveFocus(fallback);
    }
    commentsBox_->clearViews();
    if (commentsItems_.empty()) {
        commentsBox_->setVisibility(brls::Visibility::GONE);
        return;
    }
    auto* heading = new LocalizedLabel();
    heading->setFontSize(typography::kTitleSmall);
    heading->setMarginBottom(4);
    heading->setTextColor(secondaryTextColor());
    heading->setText("评论");
    commentsBox_->addView(heading);

    const size_t shown = commentsItems_.size();
    std::string commentText;
    for (size_t i = 0; i < shown; ++i) {
        const auto& comment = commentsItems_[i];
        if (i) commentText += "\n";
        commentText += comment.user;
        commentText += " · ";
        commentText += comment.content;
        if (comment.rate > 0) {
            commentText += " · " + std::to_string(comment.rate) + uiText("分");
        }
    }
    auto* list = new LocalizedLabel();
    list->setFontSize(typography::kLabelMedium);
    // Borealis Label::setLineHeight is a font-size multiplier (default ~1.25),
    // NOT pixels. Using 19.0f caused 266px per line!
    list->setLineHeight(1.35f);
    list->setTextColor(primaryTextColor());
    list->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    list->setText(commentText);
    commentsBox_->addView(list);
    brls::View* moreButton = nullptr;
    if (commentsItems_.size() < static_cast<size_t>(std::max(0, commentsTotal_))) {
        auto* moreRow = new brls::Box(brls::Axis::ROW);
        moreRow->setMarginTop(10);
        auto* more = makeChipButton("加载更多评论", false, [this]() {
            loadMoreSubjectComments();
        });
        more->setId("comments-more");
        moreRow->addView(more);
        commentsBox_->addView(moreRow);
        moreButton = more;
    }
    commentsBox_->setVisibility(brls::Visibility::VISIBLE);
    if (insideBox && moreButton) brls::Application::giveFocus(moreButton);
}

void DetailActivity::renderRuleBar() {
    if (!ruleBar_) return;
    ruleBar_->clearViews();
    ruleChipBoxes_.clear();
    ruleChipLabels_.clear();
    brls::Box* row = nullptr;
    constexpr size_t kChipsPerRow = 5;
    for (size_t i = 0; i < rules_.size(); ++i) {
        if (i % kChipsPerRow == 0) {
            row = new brls::Box();
            row->setAxis(brls::Axis::ROW);
            ruleBar_->addView(row);
        }
        brls::Label* label = nullptr;
        brls::Box* chip = makeOptionChipButton(
            ruleChipText(i), i == currentRuleIndex_,
            [this, i]() {
                onRuleClicked(i);
            },
            &label);
        ruleChipBoxes_.push_back(chip);
        ruleChipLabels_.push_back(label);
        row->addView(chip);
    }
}

std::string DetailActivity::ruleChipText(size_t index) const {
    if (index >= rules_.size()) return {};
    std::string text = uiText("源: ") + rules_[index].name;
    if (index >= slots_.size()) return text;
    switch (slots_[index].state) {
        case RuleSlotState::Idle:
            break;
        case RuleSlotState::Searching:
            text += uiText(" · 搜索中");
            break;
        case RuleSlotState::Ready:
            text += slots_[index].result.match.kind == TitleMatchKind::Exact
                        ? uiText(" · 精确")
                        : uiText(" · 近似");
            break;
        case RuleSlotState::Failed:
            text += uiText(" · 重试");
            break;
    }
    return text;
}

void DetailActivity::refreshRuleChipStyles() {
    for (size_t i = 0; i < ruleChipBoxes_.size() && i < ruleChipLabels_.size(); ++i) {
        const bool active = i == currentRuleIndex_;
        if (ruleChipBoxes_[i]) {
            ruleChipBoxes_[i]->setBackgroundColor(active ? accentColor() : surfaceRaisedColor());
            ruleChipBoxes_[i]->setBorderColor(active ? accentColor() : surfaceRaisedColor());
        }
        if (ruleChipLabels_[i]) {
            ruleChipLabels_[i]->setTextColor(active ? onAccentColor() : primaryTextColor());
            ruleChipLabels_[i]->setText(ruleChipText(i));
        }
    }
}

void DetailActivity::startAutoSearch() {
    if (!statusLabel_) return;
    if (rules_.empty()) {
        statusLabel_->setText("未找到规则文件（可放 JSON 规则至 sdmc:/switch/KazumiNX/rules/）");
        return;
    }
    autoDiscoverySettled_ = false;
    manualOverride_ = false;
    if (autoCancel_) autoCancel_->store(true);
    autoCancel_ = std::make_shared<std::atomic<bool>>(false);
    const size_t generation = ++searchGeneration_;
    const std::string preferred = LocalStore::instance().preferredRule(item_.id);
    size_t preferredIndex = rules_.size();
    std::vector<size_t> otherIndices;
    for (size_t i = 0; i < rules_.size(); ++i) {
        slots_[i].state = RuleSlotState::Idle;
        slots_[i].result = RuleQueryResult{};
        slots_[i].result.ruleIndex = i;
        slots_[i].result.ruleName = rules_[i].name;
        if (rules_[i].antiCrawler) {
            slots_[i].state = RuleSlotState::Failed;
            slots_[i].result.error = "需要验证码/浏览器环境，自动检索跳过";
            continue;
        }
        if (rules_[i].name == preferred && preferredIndex == rules_.size()) {
            preferredIndex = i;
        } else {
            otherIndices.push_back(i);
        }
    }
    auto ctx = std::make_shared<AutoSearchContext>();
    ctx->rules = rules_;
    ctx->item = item_;
    ctx->generation = generation;
    ctx->cancel = autoCancel_;
    if (preferredIndex < rules_.size()) ctx->order.push_back(preferredIndex);
    ctx->order.insert(ctx->order.end(), otherIndices.begin(), otherIndices.end());
    autoTotal_ = ctx->order.size();
    autoDone_ = 0;
    for (size_t i = 0; i < slots_.size(); ++i) {
        if (i == preferredIndex) continue;
        if (slots_[i].state == RuleSlotState::Idle) slots_[i].state = RuleSlotState::Searching;
    }
    if (preferredIndex < rules_.size()) slots_[preferredIndex].state = RuleSlotState::Searching;
    refreshRuleChipStyles();
    statusLabel_->setText(uiFormat("正在自动检索 {0} 个规则源...", {std::to_string(autoTotal_)}));
    brls::Logger::info("AutoSearch start subject-{} rules={} usable={} preferred={}",
                       item_.id, rules_.size(), autoTotal_,
                       preferredIndex < rules_.size() ? preferred : "none");

    auto alive = alive_;
    TaskWorker::instance().post([this, alive, ctx, generation]() {
        const size_t workerCount = std::min(kAutoSearchWorkers, ctx->order.size());
        std::vector<std::thread> workers;
        workers.reserve(workerCount);
        for (size_t w = 0; w < workerCount; ++w) {
            workers.emplace_back([this, alive, ctx, generation]() {
                CurlHttpClient http;
                RuleEngine engine(http);
                engine.setTimeoutSec(kAutoSearchTimeoutSec);
                while (*alive && !ctx->cancel->load()) {
                    const size_t pos = ctx->next.fetch_add(1);
                    if (pos >= ctx->order.size()) break;
                    const size_t idx = ctx->order[pos];
                    RuleQueryResult result;
                    if (const AnimekoPlaySource* animeko = findAnimekoSource(ctx->rules[idx])) {
                        result = queryAnimekoForSubject(http, *animeko, idx, ctx->item);
                    } else if (isAnikotoEnglishRule(ctx->rules[idx])) {
                        result = queryAnikotoEnglishForSubject(http, idx, ctx->item);
                    } else {
                        result = queryRuleForSubject(engine, ctx->rules[idx], idx, ctx->item);
                    }
                    brls::sync([this, alive, idx, generation, result = std::move(result)]() mutable {
                        if (!*alive || !statusLabel_ || !ruleBar_ || generation != searchGeneration_) return;
                        applyRuleResult(idx, std::move(result), true);
                        if (manualOverride_ && idx == currentRuleIndex_) displayRuleSlot(idx);
                        else if (!manualOverride_) tryEarlyAutoPick();
                    });
                }
            });
        }
        for (auto& worker : workers) worker.join();
        brls::sync([this, alive, generation]() {
            if (!*alive || !statusLabel_ || generation != searchGeneration_) return;
            finalizeAutoSearch();
        });
    });
}

void DetailActivity::applyRuleResult(size_t ruleIndex, RuleQueryResult result, bool fromAuto) {
    if (ruleIndex >= slots_.size()) return;
    slots_[ruleIndex].state = result.ok() ? RuleSlotState::Ready : RuleSlotState::Failed;
    slots_[ruleIndex].result = std::move(result);
    if (fromAuto) {
        ++autoDone_;
        if (!manualOverride_ && !autoDiscoverySettled_ && statusLabel_) {
            statusLabel_->setText(uiFormat("正在自动检索规则源... ({0}/{1})",
                                           {std::to_string(autoDone_), std::to_string(autoTotal_)}));
        }
    }
    brls::Logger::info("RuleResult rule={} ok={} title=\"{}\" score={} roads={} error={}",
                       slots_[ruleIndex].result.ruleName,
                       slots_[ruleIndex].state == RuleSlotState::Ready,
                       slots_[ruleIndex].result.matchedTitle,
                       slots_[ruleIndex].result.match.score,
                       slots_[ruleIndex].result.roads.size(),
                       slots_[ruleIndex].result.error);
    refreshRuleChipStyles();
}

void DetailActivity::finalizeAutoSearch() {
    if (!statusLabel_) return;
    if (autoDiscoverySettled_) {
        refreshRuleChipStyles();
        return;
    }
    if (manualOverride_) {
        autoDiscoverySettled_ = true;
        refreshRuleChipStyles();
        return;
    }
    std::vector<RuleQueryResult> results;
    results.reserve(slots_.size());
    for (const auto& slot : slots_) results.push_back(slot.result);
    const std::string preferred = LocalStore::instance().preferredRule(item_.id);
    const size_t chosen = chooseAutoSource(results, preferred);
    if (chosen >= rules_.size() || slots_[chosen].state != RuleSlotState::Ready) {
        roads_.clear();
        if (roadBar_) roadBar_->clearViews();
        if (episodesBox_) episodesBox_->clearViews();
        statusLabel_->setText(uiFormat(
            "未找到可用的自动匹配源（已尝试 {0} 个），可在上方手动选择规则源重试",
            {std::to_string(autoTotal_)}));
        brls::Logger::warning("AutoSearch no eligible rule for subject-{}", item_.id);
        autoDiscoverySettled_ = true;
        refreshRuleChipStyles();
        return;
    }
    commitAutoChoice(chosen, false);
}

void DetailActivity::commitAutoChoice(size_t chosen, bool early) {
    autoDiscoverySettled_ = true;
    if (autoCancel_) autoCancel_->store(true);
    if (early) {
        // Once an early exact match wins, results still in flight are no
        // longer waited for. Clear their "搜索中" chip state so they do not
        // remain visually stuck after the worker has been cancelled.
        for (size_t i = 0; i < slots_.size(); ++i) {
            if (i != chosen && slots_[i].state == RuleSlotState::Searching) {
                slots_[i].state = RuleSlotState::Idle;
            }
        }
    }
    currentRuleIndex_ = chosen;
    displayRuleSlot(chosen);
    const std::string preferred = LocalStore::instance().preferredRule(item_.id);
    const bool usedPreferred = !preferred.empty() && rules_[chosen].name == preferred;
    const auto& chosenSlot = slots_[chosen];
    statusLabel_->setText(uiFormat(
        usedPreferred ? "已按偏好选择：{0} · 匹配「{1}」 · 共 {2} 条线路"
                      : "自动选择：{0} · 匹配「{1}」 · 共 {2} 条线路",
        {rules_[chosen].name, chosenSlot.result.matchedTitle,
         std::to_string(chosenSlot.result.roads.size())}));
    brls::Logger::info("AutoSearch selected rule={} title=\"{}\" match={} score={} roads={}",
                       rules_[chosen].name, chosenSlot.result.matchedTitle,
                       chosenSlot.result.match.kind == TitleMatchKind::Exact ? "exact" : "fuzzy",
                       chosenSlot.result.match.score, chosenSlot.result.roads.size());
    refreshRuleChipStyles();
    brls::Logger::info("AutoSearch commit early={} rule={}", early ? "yes" : "no", rules_[chosen].name);
}

bool DetailActivity::tryEarlyAutoPick() {
    if (manualOverride_ || autoDiscoverySettled_ || rules_.empty()) return false;
    const std::string preferred = LocalStore::instance().preferredRule(item_.id);
    if (!preferred.empty()) {
        for (size_t i = 0; i < rules_.size(); ++i) {
            // A static-video-unsupported (dynamic WebView) rule is never an
            // automatic playback choice, even if it was saved previously.
            // Waiting for its often-8s timeout would only delay a working source.
            if (rules_[i].name == preferred && !rules_[i].staticVideoUnsupported &&
                slots_[i].state == RuleSlotState::Searching) {
                return false;  // 等记忆源先结束，和 Animeko 的偏好源优先一致
            }
        }
    }
    std::vector<RuleQueryResult> results;
    results.reserve(slots_.size());
    for (const auto& slot : slots_) results.push_back(slot.result);
    const size_t chosen = chooseAutoSource(results, preferred);
    if (chosen >= rules_.size() || slots_[chosen].state != RuleSlotState::Ready) return false;
    const bool isPreferred = !preferred.empty() && rules_[chosen].name == preferred;
    // Quick-select only exact titles (or the remembered source), like Animeko's
    // tier-0 instant phase; fuzzy candidates wait for every source to finish.
    if (slots_[chosen].result.match.kind != TitleMatchKind::Exact && !isPreferred) return false;
    commitAutoChoice(chosen, true);
    return true;
}

void DetailActivity::displayRuleSlot(size_t index) {
    if (index >= slots_.size() || !statusLabel_ || !roadBar_ || !episodesBox_) return;
    const auto& slot = slots_[index];
    roads_ = slot.result.roads;
    currentRoadIndex_ = 0;
    episodeRangeStart_ = 0;
    roadBar_->clearViews();
    episodesBox_->clearViews();
    if (slot.state == RuleSlotState::Ready && !roads_.empty()) {
        renderRoad(0);
        statusLabel_->setText(uiFormat("[{0}] 已匹配「{1}」 · 共 {2} 条线路",
                                       {rules_[index].name, slot.result.matchedTitle,
                                        std::to_string(roads_.size())}));
    } else if (slot.state == RuleSlotState::Searching) {
        statusLabel_->setText(uiFormat("[{0}] 正在搜索「{1}」...",
                                       {rules_[index].name, item_.displayName()}));
    } else {
        const std::string rawError =
            slot.result.error.empty() ? "未解析到播放线路" : slot.result.error;
        brls::Logger::warning("Rule {} failed: {}", rules_[index].name, rawError);
        const std::string message = friendlySourceError(rawError);
        std::string text = "[" + rules_[index].name + "] " + uiText(message);
        if (rawError.find("验证码") == std::string::npos &&
            rawError.find("浏览器环境") == std::string::npos) {
            text += uiText("（点上方该规则可重试）");
        }
        statusLabel_->setText(text);
    }
}

void DetailActivity::startSingleRuleQuery(size_t ruleIndex) {
    if (ruleIndex >= rules_.size() || ruleIndex >= slots_.size()) return;
    slots_[ruleIndex].state = RuleSlotState::Searching;
    slots_[ruleIndex].result = RuleQueryResult{};
    slots_[ruleIndex].result.ruleIndex = ruleIndex;
    slots_[ruleIndex].result.ruleName = rules_[ruleIndex].name;
    refreshRuleChipStyles();
    if (statusLabel_) {
        statusLabel_->setText(uiFormat("[{0}] 正在搜索「{1}」...",
                                       {rules_[ruleIndex].name, item_.displayName()}));
    }
    auto alive = alive_;
    const size_t generation = searchGeneration_;
    const KazumiRule rule = rules_[ruleIndex];
    const BangumiItem item = item_;
    TaskWorker::instance().post([this, alive, ruleIndex, generation, rule, item]() {
        CurlHttpClient http;
        RuleEngine engine(http);
        RuleQueryResult result;
        if (const AnimekoPlaySource* animeko = findAnimekoSource(rule)) {
            result = queryAnimekoForSubject(http, *animeko, ruleIndex, item);
        } else if (isAnikotoEnglishRule(rule)) {
            result = queryAnikotoEnglishForSubject(http, ruleIndex, item);
        } else {
            result = queryRuleForSubject(engine, rule, ruleIndex, item);
        }
        brls::sync([this, alive, ruleIndex, generation, result = std::move(result)]() mutable {
            if (!*alive || !statusLabel_ || generation != searchGeneration_) return;
            applyRuleResult(ruleIndex, std::move(result), false);
            if (manualOverride_ && ruleIndex == currentRuleIndex_) displayRuleSlot(ruleIndex);
        });
    });
}

void DetailActivity::onRuleClicked(size_t index) {
    if (index >= rules_.size() || index >= slots_.size()) return;
    currentRuleIndex_ = index;
    manualOverride_ = true;
    if (autoCancel_) autoCancel_->store(true);
    LocalStore::instance().setPreferredRule(item_.id, rules_[index].name);
    brls::Logger::info("Manual source selected {} for subject-{}", rules_[index].name, item_.id);
    if (slots_[index].state == RuleSlotState::Ready && !slots_[index].result.roads.empty()) {
        displayRuleSlot(index);
    } else if (slots_[index].state == RuleSlotState::Searching) {
        roads_.clear();
        currentRoadIndex_ = 0;
        episodeRangeStart_ = 0;
        if (roadBar_) roadBar_->clearViews();
        if (episodesBox_) episodesBox_->clearViews();
        if (statusLabel_) {
            statusLabel_->setText(uiFormat("[{0}] 正在搜索「{1}」...",
                                           {rules_[index].name, item_.displayName()}));
        }
    } else {
        startSingleRuleQuery(index);
    }
    refreshRuleChipStyles();
}

void DetailActivity::renderRoad(size_t roadIndex) {
    if (roadIndex >= roads_.size() || !roadBar_ || !episodesBox_) return;
    if (roadIndex != currentRoadIndex_) episodeRangeStart_ = 0;
    currentRoadIndex_ = roadIndex;

    brls::View* focus = brls::Application::getCurrentFocus();
    bool focusInRoads = false;
    for (brls::View* p = focus; p; p = p->getParent()) {
        if (p == roadBar_) {
            focusInRoads = true;
            break;
        }
    }
    if (focusInRoads && focus) {
        brls::View* root = focus;
        while (root && root->hasParent()) root = root->getParent();
        if (brls::View* fb = root ? root->getView("fav-toggle") : nullptr) {
            brls::Application::giveFocus(fb);
        }
    }
    roadBar_->clearViews();
    episodesBox_->clearViews();

    brls::Box* row = nullptr;
    brls::View* activeChip = nullptr;
    constexpr size_t kRoadsPerRow = 4;
    for (size_t i = 0; i < roads_.size(); ++i) {
        if (i % kRoadsPerRow == 0) {
            row = new brls::Box(brls::Axis::ROW);
            roadBar_->addView(row);
        }
        const std::string label = roads_[i].name + " (" +
                                  std::to_string(roads_[i].episodes.size()) + uiText("集)");
        auto* chip = makeOptionChipButton(label, i == roadIndex, [this, i]() {
            renderRoad(i);
        });
        if (i == roadIndex) activeChip = chip;
        row->addView(chip);
    }
    if (focusInRoads && activeChip) {
        brls::Application::giveFocus(activeChip);
    }
    renderEpisodes(roadIndex);
}

void DetailActivity::renderEpisodes(size_t roadIndex) {
    if (roadIndex >= roads_.size() || !episodesBox_) return;

    brls::View* focus = brls::Application::getCurrentFocus();
    bool focusInEpisodes = false;
    for (brls::View* p = focus; p; p = p->getParent()) {
        if (p == episodesBox_) {
            focusInEpisodes = true;
            break;
        }
    }
    if (focusInEpisodes && focus) {
        brls::View* root = focus;
        while (root && root->hasParent()) root = root->getParent();
        if (brls::View* fb = root ? root->getView("fav-toggle") : nullptr) {
            brls::Application::giveFocus(fb);
        }
    }
    episodesBox_->clearViews();
    const KazumiRule rule = rules_[currentRuleIndex_];
    const auto& episodes = roads_[roadIndex].episodes;
    constexpr int kEpisodePage = 50;
    const int episodeColumns = episodeGridColumns(episodeListView_);
    if (episodeRangeStart_ < 0 || episodeRangeStart_ >= static_cast<int>(episodes.size())) {
        episodeRangeStart_ = 0;
    }
    if (episodes.size() > static_cast<size_t>(kEpisodePage)) {
        brls::Box* rangeRow = nullptr;
        int rangeCount = 0;
        constexpr int kRangesPerRow = 6;
        for (int start = 0; start < static_cast<int>(episodes.size()); start += kEpisodePage) {
            if (rangeCount % kRangesPerRow == 0) {
                rangeRow = new brls::Box(brls::Axis::ROW);
                rangeRow->setMarginBottom(6);
                episodesBox_->addView(rangeRow);
            }
            const int end = std::min(start + kEpisodePage, static_cast<int>(episodes.size()));
            rangeRow->addView(makeOptionChipButton(
                std::to_string(start + 1) + "-" + std::to_string(end),
                start == episodeRangeStart_, [this, roadIndex, start]() {
                    episodeRangeStart_ = start;
                    renderEpisodes(roadIndex);
                }));
            ++rangeCount;
        }
    }

    int watchedEpisode = -1;
    for (const auto& h : LocalStore::instance().history()) {
        if (h.item.id == item_.id) {
            watchedEpisode = h.episode;
            break;
        }
    }
    brls::Box* row = nullptr;
    brls::View* firstEpisodeChip = nullptr;
    const int rangeEnd =
        std::min(episodeRangeStart_ + kEpisodePage, static_cast<int>(episodes.size()));
    for (int i = episodeRangeStart_; i < rangeEnd; ++i) {
        if ((i - episodeRangeStart_) % episodeColumns == 0) {
            row = new brls::Box(brls::Axis::ROW);
            episodesBox_->addView(row);
        }
        const auto& ep = episodes[static_cast<size_t>(i)];
        auto* episodeChip = makeOptionChipButton(
            ep.title, ep.index == watchedEpisode,
            [this, ep, rule]() { playEpisode(ep, rule); });
        episodeChip->setId("episode-" + std::to_string(ep.index));
        if (!firstEpisodeChip) firstEpisodeChip = episodeChip;
        row->addView(episodeChip);
    }
    if (focusInEpisodes && firstEpisodeChip) {
        brls::Application::giveFocus(firstEpisodeChip);
    }
}

void DetailActivity::playEpisode(const EpisodeItem& ep, const KazumiRule& rule) {
    (void)rule;
    if (resolvingEpisode_) return;
    std::vector<RuleQueryResult> results;
    results.reserve(slots_.size());
    for (const auto& slot : slots_) results.push_back(slot.result);
    // Keep enough candidates to cross rule/source boundaries. The planner
    // now interleaves first roads from other eligible rules, so a failing CDN
    // cannot consume the whole budget before reaching a healthy source.
    auto plan = buildEpisodeFallbackPlan(rules_, results, currentRuleIndex_, ep, 24);
    if (plan.empty()) {
        if (statusLabel_) statusLabel_->setText("取流失败（没有可尝试的线路）");
        return;
    }
    resolvingEpisode_ = true;
    const std::string previousStatus = statusLabel_ ? statusLabel_->getFullText() : std::string();
    if (statusLabel_) {
        statusLabel_->setText(
            plan.size() > 1
                ? uiFormat("正在解析「{0}」播放地址（失败自动换源，备选 {1} 条）...",
                           {ep.title, std::to_string(plan.size() - 1)})
                : uiFormat("正在解析「{0}」播放地址...", {ep.title}));
    }
    const BangumiItem item = item_;
    resolvePlaybackCandidates(
        item, previousStatus,
        std::make_shared<std::vector<EpisodeResolveCandidate>>(std::move(plan)), 0);
}

void DetailActivity::resolvePlaybackCandidates(
    const BangumiItem& item, const std::string& previousStatus,
    std::shared_ptr<std::vector<EpisodeResolveCandidate>> plan, size_t startIndex) {
    auto alive = alive_;
    TaskWorker::instance().post([this, alive, item, previousStatus, plan, startIndex]() {
        CurlHttpClient http;
        StaticHtmlResolver resolver(http);
        std::string lastError = "没有可尝试的线路";
        for (size_t attempt = startIndex; attempt < plan->size(); ++attempt) {
            // Stop promptly when Detail was closed or the app is exiting.
            // Checked between candidates; a currently running socket timeout
            // still bounds the wait to one request instead of all candidates.
            if (!*alive || TaskWorker::instance().isStopping()) return;
            const EpisodeResolveCandidate candidate = (*plan)[attempt];
            ResolvedStream stream;
            if (candidate.playUrl.rfind("animeko://", 0) == 0) {
                stream = resolveAnimekoEpisodeUrl(http, candidate.playUrl);
            } else {
                stream = resolver.resolve(candidate.playUrl, candidate.baseUrl);
            }
            if (!stream.ok()) {
                lastError = stream.error;
                brls::Logger::warning("PlayResolve failed rule={} episode=\"{}\" attempt={} error={}",
                                      candidate.ruleName, candidate.episodeTitle, attempt + 1,
                                      stream.error);
                continue;
            }
            // English-source resolution promises a soft English track. Fetch
            // and validate it before starting playback so a site layout change
            // cannot silently produce a video with no usable English captions.
            std::string subtitlePath;
            SubtitleTrack subtitle;
            if (!stream.subtitles.empty()) {
                subtitle = stream.subtitles.front();
                std::string subtitleError;
                if (!prepareEnglishSubtitle(http, subtitle.url, stream.headers, &subtitlePath,
                                            &subtitleError)) {
                    lastError = uiFormat("英文字幕获取失败：{0}", {subtitleError});
                    brls::Logger::warning(
                        "PlayResolve english subtitle failed rule={} episode=\"{}\" error={}",
                        candidate.ruleName, candidate.episodeTitle, subtitleError);
                    continue;
                }
            }
            if (!*alive || TaskWorker::instance().isStopping()) return;
            brls::Logger::info("PlayResolve ok rule={} episode=\"{}\" attempt={} fallback={}",
                               candidate.ruleName, candidate.episodeTitle, attempt + 1,
                               attempt > 0 ? "yes" : "no");

            // mpv can open this URL or fail later (TLS/CDN). If another
            // candidate exists, PlayerActivity pops itself and calls this on
            // the UI thread to continue immediately at the same episode.
            std::function<void()> onPlaybackFailed;
            if (attempt + 1 < plan->size()) {
                onPlaybackFailed = [this, alive, item, previousStatus, plan,
                                    next = attempt + 1]() {
                    if (!*alive || TaskWorker::instance().isStopping()) return;
                    resolvingEpisode_ = true;
                    if (statusLabel_) {
                        statusLabel_->setText("当前线路无法播放，正在自动尝试下一条来源...");
                    }
                    brls::Logger::warning("PlayResolve playback fallback next attempt={}",
                                          next + 1);
                    resolvePlaybackCandidates(item, previousStatus, plan, next);
                };
            }
            brls::sync([this, alive, item, candidate, previousStatus,
                        stream = std::move(stream),
                        subtitlePath = std::move(subtitlePath), subtitle,
                        onPlaybackFailed = std::move(onPlaybackFailed)]() mutable {
                if (!*alive || TaskWorker::instance().isStopping()) return;
                resolvingEpisode_ = false;
                // The player is pushed on top of this activity. Restore the
                // matched-source status before leaving so returning with B does
                // not leave a stale "正在解析…" line on the detail page.
                if (statusLabel_ && !previousStatus.empty()) {
                    statusLabel_->setText(previousStatus);
                }
                const double resume = LocalStore::instance().resumePosition(
                    item.id, candidate.episodeIndex);
                LocalStore::instance().recordHistory(
                    HistoryEntry{item, candidate.episodeIndex, candidate.episodeTitle, resume});
                PlayRequest req;
                req.title = item.displayName() + " - " + candidate.episodeTitle;
                req.subjectName = item.displayName();
                req.url = stream.url;
                req.headers = std::move(stream.headers);
                req.bgmSubjectId = item.id;
                req.episode = candidate.episodeIndex;
                req.startPositionSec = resume;
                req.subtitlePath = std::move(subtitlePath);
                req.subtitleLabel = subtitle.label.empty() ? "English" : subtitle.label;
                req.subtitleLanguage = subtitle.language.empty() ? "en" : subtitle.language;
                req.onPlaybackFailed = std::move(onPlaybackFailed);
                brls::Application::pushActivity(new PlayerActivity(std::move(req)));
            });
            return;
        }
        if (!*alive || TaskWorker::instance().isStopping()) return;
        brls::sync([this, alive, lastError]() {
            if (!*alive) return;
            resolvingEpisode_ = false;
            if (statusLabel_) {
                statusLabel_->setText(
                    uiFormat("取流失败：{0}", {uiText(friendlySourceError(lastError))}));
            }
        });
    });
}

}  // namespace kazumi
