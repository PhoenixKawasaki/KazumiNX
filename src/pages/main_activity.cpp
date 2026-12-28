#include "pages/main_activity.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <functional>
#include <set>

#include "core/bangumi.hpp"
#include "core/anime_title.hpp"
#include "core/bangumi_sync.hpp"
#include "core/curl_http.hpp"
#include "core/ech_http_client.hpp"
#include "core/image_accel.hpp"
#include "core/store.hpp"
#include "core/i18n.hpp"
#include <borealis/core/i18n.hpp>
#include "core/timeline_filter.hpp"
#include "core/ui_layout.hpp"
#include "core/ui_material.hpp"
#include "core/ui_typography.hpp"
#include "core/worker.hpp"
#include "pages/detail_activity.hpp"
#include "pages/info_activity.hpp"
#include "pages/log_activity.hpp"
#include "pages/player_settings_activity.hpp"
#include "view/image_loader.hpp"
#include "view/icon_label.hpp"
#include "view/anime_card.hpp"
#include "view/mpv_core.hpp"
#include "view/theme.hpp"
#include "view/touch.hpp"
#include "view/ui_dialogs.hpp"
#include "view/localized_label.hpp"

namespace kazumi {
namespace {

constexpr int kSearchPageSize = 16;
const char* kPopularTags[] = {"热门番组", "日常", "原创", "校园", "搞笑", "奇幻", "百合",
                              "恋爱",   "悬疑", "热血", "后宫", "机战", "轻改", "偶像",
                              "治愈",   "异世界"};

std::string ratingLabel(double score) {
    if (score <= 0.0) return uiText("暂无评分");
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", score);
    return uiFormat("评分 {0}", {buf});
}

std::string currentLocalProfileName() {
    const std::string current = LocalStore::instance().currentProfileId();
    for (const auto& entry : LocalStore::instance().profiles()) {
        if (entry.id == current) return entry.name;
    }
    return current;
}

void showMainExitConfirmation() {
    auto* dialog = new brls::Dialog(brls::getStr("hints/exit_hint"));
    dialog->addButton(brls::getStr("hints/cancel"), []() {});
    dialog->addButton(brls::getStr("hints/ok"), []() { brls::Application::quit(); });
    dialog->open();
}

void addPageHeading(brls::Box* root, const std::string& title, const std::string& eyebrow = {}) {
    if (!eyebrow.empty()) {
        auto* small = new LocalizedLabel();
        small->setFontSize(typography::kLabelMedium);
        small->setTextColor(secondaryTextColor());
        small->setText(eyebrow);
        root->addView(small);
    }
    auto* heading = new LocalizedLabel();
    heading->setFontSize(typography::kHeadlineLarge);
    heading->setMarginTop(eyebrow.empty() ? 0 : 2);
    heading->setMarginBottom(6);
    heading->setTextColor(primaryTextColor());
    heading->setText(title);
    root->addView(heading);
}

brls::Box* makePageHeadingRow(const std::string& title) {
    auto* row = new brls::Box(brls::Axis::ROW);
    row->setAlignItems(brls::AlignItems::CENTER);
    row->setMarginBottom(6);
    auto* heading = new LocalizedLabel();
    heading->setFontSize(typography::kHeadlineLarge);
    heading->setTextColor(primaryTextColor());
    heading->setGrow(1.0f);
    heading->setText(title);
    row->addView(heading);
    return row;
}

// One focus contract for both "load more" footers: the hidden footer is never
// a focus target, and its action pill is only focusable while actually shown.
void setLoadMoreVisible(brls::View* footer, const char* actionId, bool visible) {
    if (!footer) return;
    footer->setVisibility(visible ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    footer->setFocusable(false);
    if (auto* action = footer->getView(actionId)) action->setFocusable(visible);
}

brls::Box* makeHeaderAction(const std::string& id, const std::string& text, unsigned icon,
                            bool primary, std::function<void()> onClick) {
    auto* button = new brls::Box(brls::Axis::ROW);
    button->setId(id);
    button->setAlignItems(brls::AlignItems::CENTER);
    button->setJustifyContent(brls::JustifyContent::CENTER);
    button->setWidth(material::headerActionWidth);
    button->setHeight(material::headerActionHeight);
    button->setMarginLeft(material::headerActionSpacing);
    button->setCornerRadius(material::headerActionRadius);
    button->setHighlightCornerRadius(material::headerActionRadius);
    button->setBorderThickness(1.0f);
    button->setHideHighlightBackground(true);
    button->setFocusable(true);
    const NVGcolor accent = accentColor();
    const NVGcolor foreground = primary ? onAccentColor() : accent;
    button->setBackgroundColor(primary ? accent
                                       : blendColors(surfaceRaisedColor(), accent, 0.12f));
    button->setBorderColor(primary ? accent
                                   : blendColors(outlineColor(), accent, 0.35f));
    auto* iconLabel = new IconLabel(icon);
    iconLabel->setFontSize(material::headerActionIconFontSize);
    iconLabel->setMarginRight(material::headerActionIconGap);
    iconLabel->setTextColor(foreground);
    button->addView(iconLabel);
    auto* label = new LocalizedLabel();
    label->setFontSize(material::headerActionFontSize);
    label->setTextColor(foreground);
    label->setText(text);
    button->addView(label);
    button->registerClickAction([cb = std::move(onClick)](brls::View*) {
        cb();
        return true;
    });
    enableTouchTap(button);
    return button;
}

brls::Label* makeSectionHeading(const char* title) {
    auto* label = new LocalizedLabel();
    label->setFontSize(typography::kBodyLarge);
    label->setMarginTop(8);
    label->setMarginBottom(6);
    // Metro pivot/section label: flat accent type introduces each tile group.
    label->setTextColor(accentColor());
    label->setText(title);
    return label;
}

int todayWeekdayIndex() {
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
#if defined(_WIN32)
    localtime_s(&tmBuf, &now);
#else
    localtime_r(&now, &tmBuf);
#endif
    return (tmBuf.tm_wday + 6) % 7;  // Sunday=0 -> Monday=0
}

std::string weekdayLabel(int day) {
    static const char* kNames[7] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};
    if (day == todayWeekdayIndex()) return uiText("今天");
    return uiText(kNames[day % 7]);
}

brls::View* makeSuggestionChip(const std::string& word, std::function<void()> onClick) {
    auto* chip = new brls::Box();
    chip->setPadding(material::chipPaddingV, material::chipPaddingH,
                     material::chipPaddingV, material::chipPaddingH);
    chip->setMarginRight(material::chipMarginRight);
    chip->setMarginBottom(material::chipMarginBottom);
    chip->setCornerRadius(material::chipRadius);
    chip->setHighlightCornerRadius(material::chipRadius);
    chip->setBackgroundColor(surfaceRaisedColor());
    chip->setBorderColor(surfaceRaisedColor());
    chip->setBorderThickness(1.0f);
    chip->setFocusable(true);
    chip->setHideHighlightBackground(true);
    auto* lbl = new LocalizedLabel();
    lbl->setFontSize(material::optionChipFontSize);
    lbl->setTextColor(primaryTextColor());
    lbl->setText(word);
    chip->addView(lbl);
    chip->registerClickAction([cb = std::move(onClick)](brls::View*) {
        cb();
        return true;
    });
    enableTouchTap(chip);
    return chip;
}

// Marks tabAlive=false the instant brls::TabFrame destroys this tab's view tree.
class ScopedTabBox : public brls::Box {
public:
    explicit ScopedTabBox(std::shared_ptr<std::atomic<bool>> alive)
        : alive_(std::move(alive)) {}
    ~ScopedTabBox() override {
        if (alive_) *alive_ = false;
    }

private:
    std::shared_ptr<std::atomic<bool>> alive_;
};

brls::View* makeRowButton(const std::string& title, const std::string& subtitle,
                          std::function<void()> onClick, brls::Label** outTitle = nullptr,
                          bool showChevron = true) {
    auto* btn = new brls::Box();
    btn->setAxis(brls::Axis::ROW);
    btn->setAlignItems(brls::AlignItems::CENTER);
    btn->setPadding(material::rowPaddingV, material::rowPaddingH,
                    material::rowPaddingV, material::rowPaddingH);
    btn->setMarginBottom(material::rowMarginBottom);
    btn->setCornerRadius(material::switchCardRadius);
    btn->setHighlightCornerRadius(material::switchCardRadius);
    btn->setBackgroundColor(surfaceRaisedColor());
    btn->setBorderColor(surfaceRaisedColor());
    btn->setBorderThickness(1.0f);
    btn->setFocusable(onClick != nullptr);
    btn->setHideHighlightBackground(true);

    auto* textCol = new brls::Box();
    textCol->setAxis(brls::Axis::COLUMN);
    textCol->setGrow(1.0f);
    auto* t = new LocalizedLabel();
    if (outTitle) *outTitle = t;
    t->setFontSize(material::rowTitleFontSize);
    t->setTextColor(primaryTextColor());
    t->setText(title);
    textCol->addView(t);

    if (!subtitle.empty()) {
        auto* s = new LocalizedLabel();
        s->setFontSize(material::rowSubtitleFontSize);
        s->setMarginTop(material::rowSubtitleGap);
        s->setTextColor(secondaryTextColor());
        s->setText(subtitle);
        textCol->addView(s);
    }
    btn->addView(textCol);
    if (onClick && showChevron) {
        auto* chevron = new IconLabel(icons::kChevronRight);
        chevron->setFontSize(material::rowChevronFontSize);
        chevron->setMarginLeft(12);
        chevron->setTextColor(secondaryTextColor());
        btn->addView(chevron);
    }

    if (onClick) {
        btn->registerClickAction([cb = std::move(onClick)](brls::View*) {
            cb();
            return true;
        });
        enableTouchTap(btn);
    }
    return btn;
}

// Slim neutral trash rail placed immediately to the RIGHT of a card. Its
// height is supplied by the caller and is identical to the card on its left.
// Neutral surface/border keep the destructive action understated; the 33px
// trash glyph retains the requested 1.5x enlargement over the original 22px.
brls::Box* makeDeleteButton(const std::string& id, float height,
                            std::function<void()> onDelete) {
    auto* btn = new brls::Box(brls::Axis::ROW);
    btn->setId(id);
    btn->setWidth(material::cardDeleteWidth);
    btn->setHeight(height);
    btn->setAlignItems(brls::AlignItems::CENTER);
    btn->setJustifyContent(brls::JustifyContent::CENTER);
    btn->setCornerRadius(0.0f);
    btn->setHighlightCornerRadius(0.0f);
    btn->setBorderThickness(1.0f);
    btn->setBorderColor(surfaceRaisedColor());
    btn->setBackgroundColor(surfaceRaisedColor());
    btn->setFocusable(true);
    btn->setHideHighlightBackground(true);
    auto* icon = new IconLabel(icons::kDelete);
    icon->setFontSize(material::deleteIconSize);
    icon->setTextColor(errorColor());
    // Label natural width is measured from glyph bounds, not the symmetric
    // advance, which visually pushes the trash glyph right. Give it an exact
    // square and align the glyph to the centre of both axes.
    icon->setWidth(material::deleteIconSize);
    icon->setHeight(material::deleteIconSize);
    icon->setLineHeight(1.0f);
    icon->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    icon->setVerticalAlign(brls::VerticalAlign::CENTER);
    btn->addView(icon);
    btn->registerClickAction([cb = std::move(onDelete)](brls::View*) {
        cb();
        return true;
    });
    enableTouchTap(btn);
    return btn;
}

// Search-history individual delete: restore the compact × chip from the 0.11
// family. Same font size, vertical padding and raised surface as the word
// chip to its left, so both have exactly the same natural height.
brls::Box* makeHistoryCloseButton(const std::string& id, std::function<void()> onDelete) {
    auto* btn = new brls::Box(brls::Axis::ROW);
    btn->setId(id);
    btn->setAlignItems(brls::AlignItems::CENTER);
    btn->setJustifyContent(brls::JustifyContent::CENTER);
    btn->setPadding(material::chipPaddingV, material::iconChipPaddingH,
                    material::chipPaddingV, material::iconChipPaddingH);
    btn->setMarginRight(material::chipMarginRight);
    btn->setMarginBottom(material::chipMarginBottom);
    btn->setCornerRadius(material::chipRadius);
    btn->setHighlightCornerRadius(material::chipRadius);
    btn->setBackgroundColor(surfaceRaisedColor());
    btn->setBorderColor(surfaceRaisedColor());
    btn->setBorderThickness(1.0f);
    btn->setFocusable(true);
    btn->setHideHighlightBackground(true);
    auto* icon = new IconLabel(icons::kClose);
    icon->setFontSize(material::optionChipFontSize);
    icon->setTextColor(secondaryTextColor());
    btn->addView(icon);
    btn->registerClickAction([cb = std::move(onDelete)](brls::View*) {
        cb();
        return true;
    });
    enableTouchTap(btn);
    return btn;
}

brls::View* makeBangumiCard(const BangumiItem& item, const std::string& subtitle,
                            std::shared_ptr<std::atomic<bool>> tabAlive,
                            std::function<void()> onClick) {
    return makeAnimeHistoryCard(item, subtitle, std::move(tabAlive), std::move(onClick));
}

brls::View* makePosterCard(const BangumiItem& item,
                           std::shared_ptr<std::atomic<bool>> alive) {
    auto* card = new brls::Box();
    card->setId("subject-" + std::to_string(item.id));
    card->setAxis(brls::Axis::COLUMN);
    card->setWidth(material::posterCardWidth);
    card->setHeight(material::posterCardHeight);
    card->setPadding(material::spaceSm, material::spaceSm,
                     material::spaceSm, material::spaceSm);
    card->setMarginRight(material::spaceMd);
    card->setMarginBottom(material::spaceLg);
    card->setCornerRadius(material::switchCardRadius);
    card->setHighlightCornerRadius(material::switchCardRadius);
    card->setBackgroundColor(surfaceRaisedColor());
    card->setBorderColor(surfaceRaisedColor());
    card->setBorderThickness(1.0f);
    card->setFocusable(true);
    card->setHideHighlightBackground(true);
#ifdef KAZUMINX_ENABLE_COVERS
    auto* cover = new CoverImage();
    cover->setWidth(material::posterCoverWidth);
    cover->setHeight(material::posterCoverHeight);
    cover->setScalingType(brls::ImageScalingType::FILL);
    cover->setCornerRadius(material::switchCoverRadius);
    cover->setBackgroundColor(surfaceMutedColor());
    card->addView(cover);
    if (!item.coverUrl.empty()) ImageLoader::instance().load(cover, item.coverUrl, alive);
#else
    (void)alive;  // 封面关闭时无需生命周期令牌
#endif
    auto* title = new AnimeTitleLabel();
    title->setFontSize(material::posterTitleFontSize);
    title->setSingleLine(true);
    title->setTextColor(primaryTextColor());
    title->setAnime(item);
    title->setMarginTop(7);
    card->addView(title);
    auto* meta = new LocalizedLabel();
    meta->setFontSize(material::posterRatingFontSize);
    meta->setTextColor(secondaryTextColor());
    meta->setText(ratingLabel(item.ratingScore));
    card->addView(meta);
    card->registerClickAction([item](brls::View*) {
        brls::Application::pushActivity(new DetailActivity(item));
        return true;
    });
    enableTouchTap(card);
    return card;
}

}  // namespace

brls::View* MainActivity::createContentView() {
    const int gridWidth = brls::Application::windowWidth > 0
                              ? static_cast<int>(brls::Application::windowWidth)
                              : 1280;
    brls::Logger::info("Responsive poster grid width={} columns={}", gridWidth,
                       posterGridColumns(gridWidth));
    brls::Logger::info(
        "Metro tile layout: sharp corners=0 spacing=4/8/12/16/24/32; colors=Switch default light/dark");
    brls::Logger::info("[KazumiNX] active profile id={} name={} signedIn={}",
                       LocalStore::instance().currentProfileId(),
                       currentLocalProfileName(),
                       LocalStore::instance().bangumiAccessToken().empty() ? 0 : 1);
    auto* tabs = new brls::TabFrame();
    tabs->setWidthPercentage(100);
    tabs->setHeightPercentage(100);

    auto* sidebar = static_cast<brls::Sidebar*>(tabs->getView("brls/tab_frame/sidebar"));
    sidebar->setWidth(224);
    std::string initialSearch;
#if defined(__SWITCH__)
    if (std::ifstream sf("sdmc:/switch/KazumiNX/start_search.txt"); sf.is_open()) {
        std::getline(sf, initialSearch);
        while (!initialSearch.empty() &&
               (initialSearch.back() == '\r' || initialSearch.back() == '\n')) {
            initialSearch.pop_back();
        }
    }
#endif
    bool startFavorites = false;
#if defined(__SWITCH__)
    if (std::ifstream ff("sdmc:/switch/KazumiNX/start_favorites.txt"); ff.is_open()) {
        startFavorites = true;
    }
#endif
    tabs->addTab(uiText("推荐"), [this]() { return buildTrendingTab(); });
    tabs->addTab(uiText("时间表"), [this]() { return buildCalendarTab(); });
    tabs->addTab(uiText("搜索"), [this, initialSearch]() { return buildSearchTab(initialSearch); });
    tabs->addTab(uiText("追番"), [this]() { return buildFavoritesTab(); });
    tabs->addTab(uiText("我的"), [this]() { return buildProfileTab(); });
    constexpr int tabCount = 5;
    // Kazumi desktop rail icons: home, timeline, search, favorite, settings.
    // The labels above remain as an accessibility-safe fallback if the icon
    // font is unavailable; with the bundled MaterialIcons font they become
    // square, textless navigation tiles.
    const int iconFont = brls::Application::getFont("MaterialIcons");
    if (iconFont != brls::FONT_INVALID) {
        const unsigned iconCodepoints[tabCount] = {
            icons::kHome, icons::kTimeline, icons::kSearch, icons::kFavoriteBorder,
            icons::kSettings,
        };
        sidebar->setWidth(88);
        auto* sidebarContent = dynamic_cast<brls::Box*>(sidebar->getItem(0)->getParent());
        if (sidebarContent) sidebarContent->setPadding(16, 12, 16, 12);
        for (int i = 0; i < tabCount; ++i) {
            auto* item = sidebar->getItem(i);
            item->setWidth(64);
            item->setHeight(64);
            item->setMarginBottom(8);
            item->setAlignItems(brls::AlignItems::CENTER);
            if (auto* accent = item->getView("brls/sidebar/item_accent")) {
                accent->setWidth(0);
                accent->setHeight(0);
                accent->setMarginTop(0);
                accent->setMarginBottom(0);
                accent->setMarginLeft(0);
                accent->setMarginRight(0);
            }
            if (auto* label = dynamic_cast<brls::Label*>(
                    item->getView("brls/sidebar/item_label"))) {
                label->setFont(iconFont);
                label->setFontSize(36);
                label->setLineHeight(1.0f);
                label->setHorizontalAlign(brls::HorizontalAlign::CENTER);
                label->setVerticalAlign(brls::VerticalAlign::CENTER);
                label->setMarginTop(0);
                label->setMarginBottom(0);
                label->setMarginLeft(0);
                label->setMarginRight(0);
                label->setSingleLine(true);
            }
            item->setLabel(icons::utf8(iconCodepoints[i]));
        }
    } else {
        sidebar->getItem(0)->getParent()->setPadding(30, 24, 30, 24);
    }
    for (int i = 0; i < tabCount; ++i) {
        sidebar->getItem(i)->setId("tab-" + std::to_string(i));
        sidebar->getItem(i)->getActiveEvent()->subscribe([this, i, tabs, sidebar](brls::View*) {
            activeTab_ = i;
            // TabFrame::addTab registered its own B action on the new content
            // root. In touch input it calls dismiss(), which would pop a
            // MainActivity stacked over the startup profile picker. Replace
            // that root action so touch+B also opens the exit confirmation;
            // controller B keeps the normal "focus sidebar" behavior.
            auto& children = tabs->getChildren();
            if (children.size() <= 1) return;
            children.back()->registerAction(
                brls::getStr("hints/back"), brls::BUTTON_B,
                [sidebar](brls::View*) {
                    if (brls::Application::getInputType() == brls::InputType::TOUCH) {
                        showMainExitConfirmation();
                    } else {
                        brls::Application::giveFocus(sidebar);
                    }
                    return true;
                },
                false, false, brls::SOUND_BACK);
        });
    }
    tabs->registerAction(uiText("上一栏"), brls::BUTTON_LB, [this, tabs](brls::View*) {
        tabs->focusTab((activeTab_ + tabCount - 1) % tabCount);
        return true;
    });
    tabs->registerAction(uiText("下一栏"), brls::BUTTON_RB, [this, tabs](brls::View*) {
        tabs->focusTab((activeTab_ + 1) % tabCount);
        return true;
    });
    if (restoreTab_ >= 0 && restoreTab_ < tabCount) {
        tabs->focusTab(restoreTab_);
    } else if (!initialSearch.empty()) {
        tabs->focusTab(2);
    } else if (startFavorites) {
        tabs->focusTab(3);
    }

    auto* frame = new brls::AppletFrame(tabs);
    // wiliwili-style full-bleed content: no dock/top title bar.
    frame->setHeaderVisibility(brls::Visibility::GONE);
    frame->setFooterVisibility(brls::Visibility::VISIBLE);
    // MainActivity may sit above the startup profile picker. AppletFrame's
    // default B action would pop this Activity back to that picker, which
    // must never happen once a profile is active. Replace the frame's B
    // action with the same exit confirmation used by a root MainActivity.
    // B inside tab content still returns focus to the rail first.
    frame->registerAction(brls::getStr("hints/back"), brls::BUTTON_B,
                          [](brls::View*) {
                              showMainExitConfirmation();
                              return true;
                          },
                          false, false, brls::SOUND_BACK);
    if (!LocalStore::instance().bangumiAccessToken().empty() && !bangumiSyncAttempted_) {
        brls::sync([this]() { syncBangumiFavoritesNow(); });
    }
    return frame;
}

// Returning from DetailActivity (where the user can change a favorite bucket)
// must repaint the still-selected 追番 category immediately. Defer one tick so
// the pop transition has restored this activity before its content is rebuilt.
void MainActivity::onResume() {
    if (activeTab_ != 3 || favoritesRefreshPending_) return;
    favoritesRefreshPending_ = true;
    brls::sync([this]() {
        favoritesRefreshPending_ = false;
        if (activeTab_ != 3) return;
        const std::string focusId = favoritesSelectedCategory_ <= 5
            ? "favorites-category-" + std::to_string(favoritesSelectedCategory_)
            : std::string("favorites-category-history");
        rebuildForTheme(focusId);
        // Return from detail is also the retry point for an offline/failed
        // bucket change or unfollow, so pending local intent reaches the cloud
        // without requiring an app restart.
        if (!LocalStore::instance().bangumiAccessToken().empty())
            syncBangumiFavoritesNow();
    });
}

brls::View* MainActivity::buildCalendarTab() {
    auto tabAlive = std::make_shared<std::atomic<bool>>(true);
    calendarAlive_ = tabAlive;
    if (calendarSelectedDay_ < 0) calendarSelectedDay_ = todayWeekdayIndex();
    calendarDayBar_ = nullptr;
    calendarListBox_ = nullptr;
    calendarStatusLabel_ = nullptr;
    calendarFavoritesToggle_ = nullptr;
    calendarFavoritesToggleLabel_ = nullptr;
    calendarFavoritesToggleIcon_ = nullptr;
    calendarDayBoxes_.clear();
    calendarDayLabels_.clear();

    auto* scroll = new brls::ScrollingFrame();
    // TabFrame grows this view into the space left by the sidebar.
    scroll->setWidth(0);
    scroll->setHeightPercentage(100);

    auto* root = new ScopedTabBox(tabAlive);
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(18, 20, 18, 20);

    auto* calendarHeading = makePageHeadingRow("每日放送");
    auto* calendarFavorites = makeHeaderAction(
        "calendar-favorites-only", "只看追番",
        calendarFavoritesOnly_ ? icons::kStar : icons::kStarBorder, calendarFavoritesOnly_,
        [this]() {
            calendarFavoritesOnly_ = !calendarFavoritesOnly_;
            updateCalendarFavoritesToggle();
            renderCalendarDayBar();
            renderCalendarDay();
            brls::Logger::info("Calendar favorites filter {}",
                               calendarFavoritesOnly_ ? "on" : "off");
        });
    calendarFavoritesToggle_ = calendarFavorites;
    if (calendarFavorites->getChildren().size() >= 2) {
        calendarFavoritesToggleIcon_ =
            dynamic_cast<IconLabel*>(calendarFavorites->getChildren().front());
        calendarFavoritesToggleLabel_ =
            dynamic_cast<brls::Label*>(calendarFavorites->getChildren().back());
    }
    updateCalendarFavoritesToggle();
    calendarHeading->addView(calendarFavorites);
    calendarHeading->addView(makeHeaderAction("refresh-calendar", "刷新", icons::kRefresh, false,
                                              [this]() { refreshCalendar(); }));
    calendarHeading->setDefaultFocusedIndex(2);
    root->addView(calendarHeading);
    root->setDefaultFocusedIndex(1); // keep the weekday strip as the initial focus

    calendarDayBar_ = new brls::Box();
    calendarDayBar_->setAxis(brls::Axis::ROW);
    calendarDayBar_->setMarginTop(6);
    calendarDayBar_->setMarginBottom(10);
    root->addView(calendarDayBar_);
    renderCalendarDayBar();

    calendarStatusLabel_ = new LocalizedLabel();
    calendarStatusLabel_->setFontSize(typography::kBodyMedium);
    calendarStatusLabel_->setTextColor(secondaryTextColor());
    calendarStatusLabel_->setMarginBottom(10);
    calendarStatusLabel_->setText("正在从 Bangumi 获取每日放送...");
    root->addView(calendarStatusLabel_);

    calendarListBox_ = new brls::Box();
    calendarListBox_->setAxis(brls::Axis::COLUMN);
    calendarListBox_->setMarginTop(6);
    root->addView(calendarListBox_);

    scroll->setContentView(root);
    refreshCalendar();
    return scroll;
}

brls::View* MainActivity::buildTrendingTab() {
    auto tabAlive = std::make_shared<std::atomic<bool>>(true);
    trendingAlive_ = tabAlive;
    trendingListBox_ = nullptr;
    trendingScroll_ = nullptr;
    trendingStatusLabel_ = nullptr;
    trendingMoreButton_ = nullptr;

    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidth(0);
    scroll->setHeightPercentage(100);
    trendingScroll_ = scroll;

    auto* root = new ScopedTabBox(tabAlive);
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(18, 20, 18, 20);

    auto* trendingHeading = makePageHeadingRow("热门番组");
    trendingHeading->addView(makeHeaderAction("refresh-trending", "刷新", icons::kRefresh, false,
                                              [this]() { refreshTrending(); }));
    // Keep the original controller entry point (refresh pill) as default; the
    // status label is now pure information.
    trendingHeading->setDefaultFocusedIndex(1);
    root->addView(trendingHeading);
    root->setDefaultFocusedIndex(0);

    auto* loadMore = makeHeaderAction("trending-load-more", "加载更多", icons::kExpandMore,
                                     true, [this]() {
        if (trendingLoading_ || !trendingHasMore_) return;
        brls::Logger::info("Trending touch load more");
        refreshTrending(true);
    });
    loadMore->setMarginLeft(0.0f);
    // A GONE footer can still be reached by controller focus traversal in
    // Borealis. Keep the child explicitly unfocusable until results exist.
    loadMore->setFocusable(false);
    auto* loadMoreFooter = new brls::Box(brls::Axis::ROW);
    loadMoreFooter->setAlignItems(brls::AlignItems::CENTER);
    loadMoreFooter->setJustifyContent(brls::JustifyContent::CENTER);
    loadMoreFooter->setMarginTop(material::spaceSm);
    loadMoreFooter->setMarginBottom(material::spaceMd);
    loadMoreFooter->addView(loadMore);
    loadMoreFooter->setVisibility(brls::Visibility::GONE);
    loadMoreFooter->setFocusable(false);
    trendingMoreButton_ = loadMoreFooter;
    trendingTagBar_ = nullptr;
    trendingTagBoxes_.clear();
    trendingTagLabels_.clear();
    // Compact paged ActionChip strip: six categories + a "more" chip per page.
    // One row keeps the poster grid above the fold on the 720p target.
    trendingTagBar_ = new brls::Box(brls::Axis::ROW);
    trendingTagBar_->setMarginTop(2);
    trendingTagBar_->setMarginBottom(4);
    root->addView(trendingTagBar_);
    renderTrendingTagBar();

    trendingStatusLabel_ = new LocalizedLabel();
    trendingStatusLabel_->setFontSize(typography::kBodyMedium);
    trendingStatusLabel_->setTextColor(secondaryTextColor());
    trendingStatusLabel_->setMarginTop(6);
    trendingStatusLabel_->setMarginBottom(12);
    trendingStatusLabel_->setText("正在从 Bangumi 获取热门趋势...");
    trendingStatusLabel_->setId("trending-status");
    root->addView(trendingStatusLabel_);
    scroll->registerAction(uiText("加载更多"), brls::BUTTON_LSB, [this](brls::View*) {
        if (trendingLoading_ || !trendingHasMore_) return false;
        refreshTrending(true);
        return true;
    }, true);
    scroll->registerAction(uiText("回到顶部"), brls::BUTTON_RSB, [this](brls::View*) {
        if (!trendingScroll_ || !trendingListBox_) return false;
        trendingScroll_->setContentOffsetY(0.0f, false);
        brls::View* firstCard = nullptr;
        if (!trendingItems_.empty()) {
            firstCard = trendingListBox_->getView("subject-" +
                                                  std::to_string(trendingItems_.front().id));
        }
        if (firstCard) brls::Application::giveFocus(firstCard);
        brls::Logger::info("Trending back to top");
        return true;
    }, true);

    trendingListBox_ = new brls::Box();
    trendingListBox_->setAxis(brls::Axis::COLUMN);
    trendingListBox_->setMarginTop(8);
    root->addView(trendingListBox_);
    // Pagination belongs after the last poster card, not in the title toolbar.
    // The footer wrapper is toggled as one unit so its margins collapse with
    // the button when there is no next page or while a request is running.
    root->addView(loadMoreFooter);
    // Controller path: L3 loads the next page (registered below on root).
    // The bottom touch row is intentionally omitted until the 720p layout
    // budget allows another visible control without disturbing focus restore.
    scroll->setContentView(root);
    refreshTrending();
    return scroll;
}

brls::View* MainActivity::buildSearchTab(const std::string& initialKeyword) {
    auto tabAlive = std::make_shared<std::atomic<bool>>(true);
    searchAlive_ = tabAlive;
    searchListBox_ = nullptr;
    searchHistoryBox_ = nullptr;
    searchStatusLabel_ = nullptr;
    searchMoreButton_ = nullptr;
    searchLoading_ = false;

    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidth(0);
    scroll->setHeightPercentage(100);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);

    auto* root = new ScopedTabBox(tabAlive);
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(18, 20, 18, 20);

    // The search box is the page's title as well as its only input control:
    // no duplicate page heading and no filter panels above the results.
    auto* searchButton = makeRowButton(
        "搜索番剧", "按 A 或轻触打开系统键盘 · 支持中英文关键词", [this]() {
            brls::Application::getImeManager()->openForText(
                [this](std::string text) {
                    if (!text.empty()) performSearch(text, false);
                },
                uiText("搜索番剧"), uiText("输入番剧名"), 48, "");
        });
    searchButton->setId("search-box");
    searchButton->setBorderColor(outlineColor());
    searchButton->setMarginBottom(10);
    root->addView(searchButton);

    // Results sit immediately below the search box. The status label is also
    // the visible feedback for loading/errors/cleared history; it stays hidden
    // in the fresh idle state so only the three search elements are visible.
    searchStatusLabel_ = new LocalizedLabel();
    searchStatusLabel_->setId("search-status");
    searchStatusLabel_->setFontSize(typography::kBodyMedium);
    searchStatusLabel_->setTextColor(secondaryTextColor());
    searchStatusLabel_->setMarginTop(2);
    searchStatusLabel_->setMarginBottom(8);
    searchStatusLabel_->setVisibility(brls::Visibility::GONE);
    root->addView(searchStatusLabel_);

    searchListBox_ = new brls::Box();
    searchListBox_->setAxis(brls::Axis::COLUMN);
    root->addView(searchListBox_);

    // Match the recommendation page's load-more exactly: same header-action
    // pill (expand icon + primary fill) centred in the same spaced footer.
    auto* loadMore = makeHeaderAction("search-more", "加载更多", icons::kExpandMore, true,
                                     [this]() {
        if (searchLoading_ || !searchHasMore_) return;
        brls::Logger::info("Search touch load more");
        performSearch(searchKeyword_, true);
    });
    loadMore->setMarginLeft(0.0f);
    auto* loadMoreFooter = new brls::Box(brls::Axis::ROW);
    loadMoreFooter->setAlignItems(brls::AlignItems::CENTER);
    loadMoreFooter->setJustifyContent(brls::JustifyContent::CENTER);
    loadMoreFooter->setMarginTop(material::spaceSm);
    loadMoreFooter->setMarginBottom(material::spaceMd);
    loadMoreFooter->addView(loadMore);
    loadMoreFooter->setVisibility(brls::Visibility::GONE);
    loadMoreFooter->setFocusable(false);
    searchMoreButton_ = loadMoreFooter;
    root->addView(loadMoreFooter);
    // The footer is GONE in the idle state; its still-visible child must be
    // explicitly unfocusable or getDefaultFocus() will return it and produce
    // the stray highlight at the top-left of the search page.
    setLoadMoreVisible(searchMoreButton_, "search-more", false);

    // Local recent searches. Tapping a word searches it again. There are no
    // per-row delete crosses: the only history action is clear-all below.
    auto* historyHeading = new LocalizedLabel();
    historyHeading->setFontSize(typography::kBodyLarge);
    historyHeading->setMarginTop(6);
    historyHeading->setMarginBottom(8);
    historyHeading->setTextColor(secondaryTextColor());
    historyHeading->setText("搜索记录");
    root->addView(historyHeading);
    searchHistoryBox_ = new brls::Box();
    searchHistoryBox_->setAxis(brls::Axis::COLUMN);
    root->addView(searchHistoryBox_);
    renderSearchHistory();

    auto* clearHistoryButton = makeRowButton(
        "清空搜索记录", "删除本地保存的搜索历史（不影响收藏与观看历史）", [this]() {
            confirmDestructive("清空全部搜索记录？此操作不可撤销。", [this]() {
                const size_t count = LocalStore::instance().searchHistory().size();
                LocalStore::instance().clearSearchHistory();
                renderSearchHistory();
                brls::Logger::info("Search history cleared: {} items", count);
                if (searchStatusLabel_) {
                    searchStatusLabel_->setVisibility(brls::Visibility::VISIBLE);
                    searchStatusLabel_->setText("已清空搜索记录");
                }
            }, "确认清空");
        });
    clearHistoryButton->setId("search-clear-history");
    root->addView(clearHistoryButton);

    scroll->setContentView(root);
    if (!initialKeyword.empty()) {
        performSearch(initialKeyword, false);
    } else if (!searchItems_.empty()) {
        renderSearchResults();
        searchStatusLabel_->setVisibility(brls::Visibility::VISIBLE);
        searchStatusLabel_->setText(uiFormat(
            "搜索「{0}」已找到 {1} 部番剧{2}",
            {searchKeyword_, std::to_string(searchItems_.size()),
             searchHasMore_ ? uiText(" · 可加载更多") : std::string()}));
    }
    return scroll;
}

brls::View* MainActivity::buildFavoritesTab() {
    auto tabAlive = std::make_shared<std::atomic<bool>>(true);

    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidth(0);
    scroll->setHeightPercentage(100);

    auto* root = new ScopedTabBox(tabAlive);
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(18, 20, 18, 20);

    addPageHeading(root, "追番与历史");
    // Animeko-style five collection buckets + local watch history. Six
    // horizontally laid-out chips mirror the weekday selector in 每日放送.
    const auto favs = LocalStore::instance().favorites();
    static const char* kBucketNames[] = {"想看", "在看", "看过", "搁置", "抛弃"};
    auto* categoryBar = new brls::Box(brls::Axis::ROW);
    categoryBar->setMarginTop(2);
    categoryBar->setMarginBottom(12);
    for (int category = 1; category <= 6; ++category) {
        size_t count = 0;
        if (category <= 5) {
            for (const auto& item : favs)
                if (LocalStore::instance().favoriteStatus(item.id) == category) ++count;
        } else {
            count = LocalStore::instance().history().size();
        }
        auto* chip = new brls::Box();
        chip->setId(category <= 5 ? "favorites-category-" + std::to_string(category)
                                  : std::string("favorites-category-history"));
        chip->setPadding(material::chipPaddingV, material::chipPaddingH,
                         material::chipPaddingV, material::chipPaddingH);
        chip->setMarginRight(material::chipMarginRight);
        chip->setBorderThickness(1.0f);
        const bool active = category == favoritesSelectedCategory_;
        chip->setBackgroundColor(active ? accentColor() : surfaceRaisedColor());
        chip->setBorderColor(active ? accentColor() : surfaceRaisedColor());
        chip->setFocusable(true);
        chip->setHideHighlightBackground(true);
        auto* label = new LocalizedLabel();
        label->setFontSize(material::optionChipFontSize);
        label->setTextColor(active ? onAccentColor() : primaryTextColor());
        label->setText(uiText(category <= 5 ? kBucketNames[category - 1] : "历史记录") + " " +
                       std::to_string(count));
        chip->addView(label);
        const int captured = category;
        chip->registerClickAction([this, captured](brls::View*) {
            if (favoritesSelectedCategory_ == captured) return true;
            favoritesSelectedCategory_ = captured;
            const std::string focusId = captured <= 5
                ? "favorites-category-" + std::to_string(captured)
                : std::string("favorites-category-history");
            brls::sync([this, focusId]() { rebuildForTheme(focusId); });
            return true;
        });
        enableTouchTap(chip);
        categoryBar->addView(chip);
    }
    root->addView(categoryBar);

    const auto hist = LocalStore::instance().history();
    if (favoritesSelectedCategory_ == 6) {
    auto* histHeader = new LocalizedLabel();
    histHeader->setId("watch-history-header");
    histHeader->setFontSize(typography::kTitleMedium);
    histHeader->setTextColor(secondaryTextColor());
    histHeader->setMarginTop(16);
    histHeader->setMarginBottom(12);
    histHeader->setText(uiFormat("历史记录 ({0})", {std::to_string(hist.size())}));
    root->addView(histHeader);

    if (hist.empty()) {
        auto* empty = new LocalizedLabel();
        empty->setId("watch-history-empty");
        empty->setFontSize(typography::kBodyLarge);
        empty->setMarginBottom(12);
        empty->setTextColor(secondaryTextColor());
        empty->setText("暂无观看历史。");
        root->addView(empty);
    } else {
        for (const auto& h : hist) {
            const std::string episode = h.episodeTitle.empty()
                                            ? uiFormat("第{0}集", {std::to_string(h.episode)})
                                            : h.episodeTitle;
            std::string sub = uiFormat("看到 {0}  ·  Bangumi #{1}",
                                       {episode, std::to_string(h.item.id)});
            const BangumiItem item = h.item;
            const std::string deleteId = "watch-history-delete-" + std::to_string(item.id);
            auto* historyRow = new brls::Box(brls::Axis::ROW);
            historyRow->setAlignItems(brls::AlignItems::CENTER);
            historyRow->setMarginBottom(material::spaceSm);
            auto* card = makeBangumiCard(item, sub, tabAlive, [item]() {
                brls::Application::pushActivity(new DetailActivity(item));
            });
            card->setGrow(1.0f);
            card->setShrink(1.0f);
            card->setMarginBottom(0);
            card->setId("watch-history-card-" + std::to_string(item.id));
            historyRow->addView(card);
            auto* deleteButton = makeDeleteButton(deleteId, material::historyCardHeight, [this, item]() {
                confirmDestructive(uiFormat("删除「{0}」的观看记录？该条目的本地播放进度也会清除。",
                                            {displayAnimeTitle(item)}),
                                   [this, item]() {
                    if (!LocalStore::instance().removeHistory(item.id)) return;
                    brls::Logger::info("Watch history removed from card: {}", item.id);
                    std::string focusId = "tab-3";
                    const auto remainingHistory = LocalStore::instance().history();
                    if (!remainingHistory.empty()) {
                        focusId = "watch-history-delete-" +
                                  std::to_string(remainingHistory.front().item.id);
                    } else {
                        const auto remainingFavs = LocalStore::instance().favorites();
                        if (!remainingFavs.empty()) {
                            focusId = "subject-" + std::to_string(remainingFavs.front().id);
                        }
                    }
                    brls::sync([this, focusId]() { rebuildForTheme(focusId); });
                }, "确认删除");
            });
            deleteButton->setMarginLeft(material::spaceSm);
            historyRow->addView(deleteButton);
            root->addView(historyRow);
        }
    }
    } else {
        const int selectedStatus = std::max(1, std::min(5, favoritesSelectedCategory_));
        std::vector<BangumiItem> filtered;
        for (const auto& item : favs)
            if (LocalStore::instance().favoriteStatus(item.id) == selectedStatus)
                filtered.push_back(item);
        auto* favHeader = new LocalizedLabel();
        favHeader->setId("favorites-header");
        favHeader->setFontSize(typography::kTitleMedium);
        favHeader->setTextColor(secondaryTextColor());
        favHeader->setMarginBottom(12);
        favHeader->setText(uiFormat("我的追番 · {0} ({1})",
                                    {uiText(kBucketNames[selectedStatus - 1]),
                                     std::to_string(filtered.size())}));
        root->addView(favHeader);
        if (filtered.empty()) {
            auto* empty = new LocalizedLabel();
            empty->setId("favorites-empty");
            empty->setFontSize(typography::kBodyLarge);
            empty->setMarginBottom(20);
            empty->setTextColor(secondaryTextColor());
            empty->setText(uiFormat("「{0}」分类暂无番剧：在详情页切换「分类」或加入追番。",
                                    {uiText(kBucketNames[selectedStatus - 1])}));
            root->addView(empty);
        } else {
            brls::Box* row = nullptr;
            const int columns = posterGridColumns(static_cast<int>(brls::Application::windowWidth));
            for (size_t i = 0; i < filtered.size(); ++i) {
                if (i % columns == 0) {
                    row = new brls::Box(brls::Axis::ROW);
                    root->addView(row);
                }
                row->addView(makePosterCard(filtered[i], tabAlive));
            }
        }
    }

    scroll->setContentView(root);
    return scroll;
}

void MainActivity::renderSearchHistory() {
    if (!searchHistoryBox_) return;
    searchHistoryBox_->clearViews();
    const auto history = LocalStore::instance().searchHistory();
    if (history.empty()) {
        auto* empty = new LocalizedLabel();
        empty->setFontSize(typography::kLabelMedium);
        empty->setMarginBottom(8);
        empty->setTextColor(secondaryTextColor());
        empty->setText("暂无搜索记录");
        searchHistoryBox_->addView(empty);
        return;
    }
    const int windowWidth = brls::Application::windowWidth > 0
                                ? static_cast<int>(brls::Application::windowWidth)
                                : 1280;
    const float availableWidth = std::max(320.0f, static_cast<float>(windowWidth - 224 - 56));
    auto estimatedTextWidth = [](const std::string& text) {
        float w = 0.0f;
        for (size_t i = 0; i < text.size();) {
            unsigned char c = static_cast<unsigned char>(text[i]);
            if (c < 0x80) { w += 8.4f; i += 1; }
            else { w += material::optionChipFontSize; i += c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2; }
        }
        return w;
    };
    brls::Box* row = nullptr;
    float usedWidth = 0.0f;
    for (size_t i = 0; i < history.size(); ++i) {
        const std::string word = history[i];
        const float chipWidth = estimatedTextWidth(word) +
                                2.0f * material::chipPaddingH + 2.0f;
        const float closeWidth = material::optionChipFontSize +
                                 2.0f * material::iconChipPaddingH + 2.0f;
        const float itemWidth = chipWidth + 4.0f + closeWidth + material::chipMarginRight;
        if (!row || usedWidth + itemWidth > availableWidth) {
            row = new brls::Box(brls::Axis::ROW);
            row->setAlignItems(brls::AlignItems::CENTER);
            row->setMarginBottom(material::chipMarginBottom);
            searchHistoryBox_->addView(row);
            usedWidth = 0.0f;
        }
        auto* wordChip = makeSuggestionChip(word, [this, word]() {
            brls::View* root = brls::Application::getCurrentFocus();
            while (root && root->hasParent()) root = root->getParent();
            if (brls::View* anchor = root ? root->getView("search-clear-history") : nullptr)
                brls::Application::giveFocus(anchor);
            performSearch(word, false);
        });
        wordChip->setId("history-word-" + std::to_string(i));
        wordChip->setMarginRight(0);
        wordChip->setMarginBottom(0);
        row->addView(wordChip);

        auto* deleteButton = makeHistoryCloseButton("history-delete-" + std::to_string(i),
            [this, word]() {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* anchor = root ? root->getView("search-box") : nullptr;
                confirmDestructive(uiFormat("删除搜索记录「{0}」？", {word}),
                                   [this, word, anchor]() {
                    if (anchor) brls::Application::giveFocus(anchor);
                    LocalStore::instance().removeSearchHistory(word);
                    renderSearchHistory();
                    brls::View* rootNow = brls::Application::getCurrentFocus();
                    while (rootNow && rootNow->hasParent()) rootNow = rootNow->getParent();
                    std::string nextId = "search-box";
                    if (!LocalStore::instance().searchHistory().empty())
                        nextId = "history-delete-0";
                    if (brls::View* next = rootNow ? rootNow->getView(nextId) : nullptr)
                        brls::Application::giveFocus(next);
                    if (searchStatusLabel_) {
                        searchStatusLabel_->setVisibility(brls::Visibility::VISIBLE);
                        searchStatusLabel_->setText(uiFormat("已删除搜索记录「{0}」", {word}));
                    }
                    brls::Logger::info("Search history single delete: {}", word);
                }, "确认删除");
            });
        deleteButton->setMarginLeft(4);
        deleteButton->setMarginRight(material::chipMarginRight);
        deleteButton->setMarginBottom(0);
        row->addView(deleteButton);
        usedWidth += itemWidth;
    }
}

void MainActivity::renderSearchResults() {
    if (!searchListBox_ || !searchAlive_) return;
    searchListBox_->clearViews();
    brls::Box* row = nullptr;
    const int columns = posterGridColumns(static_cast<int>(brls::Application::windowWidth));
    for (size_t i = 0; i < searchItems_.size(); ++i) {
        if (i % columns == 0) {
            row = new brls::Box(brls::Axis::ROW);
            searchListBox_->addView(row);
        }
        row->addView(makePosterCard(searchItems_[i], searchAlive_));
    }
    if (searchMoreButton_) {
        setLoadMoreVisible(searchMoreButton_, "search-more",
                           searchHasMore_ && !searchLoading_ && !searchItems_.empty());
    }
}

// Two-way sync for the five Animeko/Bangumi collection buckets (1..5).
void MainActivity::syncBangumiFavoritesNow() {
    const std::string token = LocalStore::instance().bangumiAccessToken();
    const std::string username = LocalStore::instance().bangumiUsername();
    if (token.empty() || username.empty() || bangumiSyncRunning_) return;
    bangumiSyncRunning_ = true;
    bangumiSyncAttempted_ = true;
    bangumiSyncSummary_ = uiText("正在同步追番...");
    TaskWorker::instance().post([this, token, username]() {
        EchHttpClient http;
        BangumiSyncApi api(http);
        auto remote = api.fetchDoing(username, token);
        std::string summary;
        if (!remote.ok()) {
            summary = remote.error;
        } else {
            int pulled = 0;
            int pushed = 0;
            int removed = 0;
            int failed = 0;
            std::map<int, int> remoteStatus;
            std::map<int, long long> remoteUpdatedAt;
            for (size_t i = 0; i < remote.entries.size(); ++i) {
                remoteStatus[remote.entries[i].first] = remote.entries[i].second;
                remoteUpdatedAt[remote.entries[i].first] =
                    i < remote.updatedAt.size() ? remote.updatedAt[i] : 0;
            }
            for (const auto& [id, status] : remoteStatus) {
                if (LocalStore::instance().isFavorite(id)) {
                    const int localStatus = LocalStore::instance().favoriteStatus(id);
                    const long long localTs = LocalStore::instance().favoriteUpdatedAt(id);
                    const long long remoteTs = remoteUpdatedAt[id];
                    // Both sides have a copy: newer timestamp wins. Legacy local
                    // rows without a timestamp defer to a timestamped remote.
                    if (localStatus != status && remoteTs > 0 &&
                        (localTs == 0 || remoteTs > localTs)) {
                        LocalStore::instance().setFavoriteStatus(id, status, remoteTs);
                        ++pulled;
                        brls::Logger::info(
                            "Bangumi sync conflict subject={} remote wins remoteTs={} localTs={}",
                            id, remoteTs, localTs);
                    }
                    continue;
                }
                if (LocalStore::instance().favoriteRemovedAt(id) > 0) {
                    std::string error;
                    if (api.removeDoing(id, token, &error)) ++removed;
                    else {
                        ++failed;
                        brls::Logger::warning("Bangumi tombstone delete {} failed: {}", id,
                                              error);
                    }
                    continue;
                }
                auto subject = api.fetchSubject(id, token);
                if (subject.ok() && LocalStore::instance().toggleFavorite(subject.item)) {
                    LocalStore::instance().setFavoriteStatus(id, status, remoteUpdatedAt[id]);
                    ++pulled;
                } else ++failed;
            }
            const auto local = LocalStore::instance().favorites();
            for (const auto& item : local) {
                const int localStatus = LocalStore::instance().favoriteStatus(item.id);
                auto remoteIt = remoteStatus.find(item.id);
                if (remoteIt != remoteStatus.end() && remoteIt->second == localStatus) continue;
                std::string error;
                if (api.addDoing(item.id, token, &error,
                                 localStatus)) {
                    ++pushed;
                    remoteStatus[item.id] = localStatus;
                    // Mark the successful upload as the latest local version so
                    // the next poll does not treat the old remote row as newer.
                    LocalStore::instance().setFavoriteStatus(item.id, localStatus);
                }
                else {
                    ++failed;
                    brls::Logger::warning("Bangumi push favorite {} failed: {}", item.id, error);
                }
            }
            summary = uiFormat(
                "追番已同步：云端→本地 {0}，本地→云端 {1}{2}{3}",
                {std::to_string(pulled), std::to_string(pushed),
                 removed ? uiFormat("，云端移除 {0}", {std::to_string(removed)}) : std::string(),
                 failed ? uiFormat("，失败 {0}", {std::to_string(failed)}) : std::string()});
        }
        brls::sync([this, summary]() {
            bangumiSyncRunning_ = false;
            bangumiSyncSummary_ = summary;
            brls::Logger::info("Bangumi favorite sync finished: {}", summary);
            if (activeTab_ == 4) rebuildForTheme("bangumi-auth");
            else if (activeTab_ == 3) {
                const std::string focusId = favoritesSelectedCategory_ <= 5
                    ? "favorites-category-" + std::to_string(favoritesSelectedCategory_)
                    : std::string("favorites-category-history");
                rebuildForTheme(focusId);
            }
        });
    });
}

void MainActivity::performSearch(const std::string& keyword, bool append) {
    if (keyword.empty()) return;
    if (append && (searchLoading_ || !searchHasMore_)) return;
    auto alive = searchAlive_;
    if (!append) {
        searchKeyword_ = keyword;
        searchItems_.clear();
        searchOffset_ = 0;
        searchHasMore_ = false;
        LocalStore::instance().addSearchHistory(keyword);
        // Defer the rebuild until after the tapped history chip's click
        // callback has returned. Clearing it synchronously here invalidated
        // the focused child and froze the UI on a history-triggered search.
        if (alive) {
            brls::sync([this, alive]() {
                if (*alive && searchAlive_ == alive) renderSearchHistory();
            });
        }
    }
    if (searchStatusLabel_) {
        searchStatusLabel_->setVisibility(brls::Visibility::VISIBLE);
        searchStatusLabel_->setText(append ? std::string("正在加载更多搜索结果...")
                                           : uiFormat("正在搜索「{0}」...", {keyword}));
    }
    if (!append) {
        searchItems_.clear();
        renderSearchResults();
    }
    searchLoading_ = true;
    setLoadMoreVisible(searchMoreButton_, "search-more", false);
    if (!alive) return;
    const int offset = searchOffset_;
    const int generation = ++searchGeneration_;
    // Pure keyword search with Bangumi defaults (relevance, no persisted or
    // hidden filters). The filter UI and its saved state are no longer read.
    TaskWorker::instance().post([this, alive, keyword, append, offset, generation]() {
        if (!*alive) return;
        EchHttpClient http;
        BangumiApi api(http);
        auto res = api.searchSubjects(keyword, kSearchPageSize, offset);
        brls::sync([this, alive, keyword, append, generation,
                    res = std::move(res)]() mutable {
            if (!*alive || !searchAlive_ || alive != searchAlive_ || !searchListBox_ ||
                !searchStatusLabel_ || generation != searchGeneration_) {
                return;
            }
            searchLoading_ = false;
            if (!res.ok()) {
                brls::Logger::warning("Bangumi search '{}' failed: {}", keyword, res.error);
                if (!append) {
                    searchItems_.clear();
                    renderSearchResults();
                    searchStatusLabel_->setText("搜索失败，请检查网络后重试");
                } else {
                    searchStatusLabel_->setText("加载更多失败，请再次点「加载更多」重试");
                    setLoadMoreVisible(searchMoreButton_, "search-more",
                                       searchHasMore_ && !searchItems_.empty());
                }
                return;
            }
            const size_t got = res.items.size();
            if (append) {
                for (auto& item : res.items) {
                    bool duplicate = false;
                    for (const auto& old : searchItems_) {
                        if (old.id == item.id) { duplicate = true; break; }
                    }
                    if (!duplicate) searchItems_.push_back(std::move(item));
                }
            } else {
                searchItems_ = std::move(res.items);
            }
            searchOffset_ += static_cast<int>(got);
            searchHasMore_ = got >= static_cast<size_t>(kSearchPageSize);
            renderSearchResults();
            if (searchItems_.empty()) {
                searchStatusLabel_->setText(
                    uiFormat("未找到与「{0}」相关的番剧，可换个关键词", {keyword}));
            } else {
                brls::Logger::info("Bangumi search '{}' ok: {} items (page got {})",
                                   keyword, searchItems_.size(), got);
                searchStatusLabel_->setText(uiFormat(
                    "搜索「{0}」已找到 {1} 部番剧{2}",
                    {keyword, std::to_string(searchItems_.size()),
                     searchHasMore_ ? uiText(" · 可加载更多") : std::string()}));
            }
        });
    });
}

brls::View* MainActivity::buildProfileTab() {
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidth(0);
    scroll->setHeightPercentage(100);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);

    auto* root = new brls::Box();
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(18, 20, 18, 20);

    addPageHeading(root, "我的");
    const bool appMode = brls::Application::getPlatform()->isApplicationMode();
    auto* envLabel = new LocalizedLabel();
    envLabel->setFontSize(typography::kBodyMedium);
    envLabel->setTextColor(secondaryTextColor());
    envLabel->setMarginBottom(12);
    envLabel->setText(appMode ? "KazumiNX   ·   应用模式" : "KazumiNX   ·   小程序模式");
    root->addView(envLabel);

    // 外观分组：只保留Switch深浅色主题与Kazumi式OLED纯黑。
    root->addView(makeSectionHeading(settingsSectionTitle(0)));
    const std::string themeText = uiText(themeMode() == 2 ? "跟随系统"
                                                          : themeMode() == 1 ? "深色" : "浅色");
    auto* themeButton = makeRowButton(
        uiText("深浅色主题：") + themeText,
        "按 A 或轻触切换：深色 / 浅色 / 跟随系统",
        [this]() {
            themeMode() = nextThemeMode(themeMode());
            applyThemeMode();
            saveThemePreference();
            brls::Logger::info("Theme mode {}", themeMode());
            brls::sync([this]() { rebuildForTheme("theme-toggle"); });
        },
        nullptr, false);
    themeButton->setId("theme-toggle");
    root->addView(themeButton);

    auto* oledButton = makeRowButton(
        uiText("OLED 纯黑：") + uiText(oledMode() ? "开" : "关"),
        darkTheme() ? "深色主题下使用纯黑背景与深色卡片"
                    : "仅深色主题下生效（当前为浅色主题）",
        [this]() {
            oledMode() = !oledMode();
            applyThemeMode();
            saveOledPreference();
            brls::Logger::info("OLED mode {}", oledMode() ? "on" : "off");
            brls::sync([this]() { rebuildForTheme("oled-toggle"); });
        },
        nullptr, false);
    oledButton->setId("oled-toggle");
    root->addView(oledButton);

    auto* languageButton = makeRowButton(
        uiFormat("界面语言：{0}", {uiLanguageName(uiLanguage())}),
        "按 A 或轻触切换：简体中文 / 繁體中文 / English",
        [this]() {
            const UiLanguage next = nextUiLanguage(uiLanguage());
            setUiLanguage(next);
            brls::loadTranslationsForLocale(uiLanguageBorealisLocale(next));
            LocalStore::instance().setUiLanguageCode(uiLanguageCode(next));
            brls::Logger::info("Interface language {}", uiLanguageCode(next));
            brls::sync([this]() { rebuildForTheme("language-toggle"); });
        },
        nullptr, false);
    languageButton->setId("language-toggle");
    root->addView(languageButton);

    // 网络类型分组
    root->addView(makeSectionHeading(settingsSectionTitle(1)));
    auto accelTitleSlot = std::make_shared<brls::Label*>(nullptr);
    auto accelLabelText = []() -> std::string {
        return uiText("加载类型：") +
               uiText(imageAcceleration() == ImageAcceleration::Direct    ? "直连"
                     : imageAcceleration() == ImageAcceleration::Mirror ? "镜像"
                                                                        : "ECH");
    };
    brls::Label* accelTitle = nullptr;
    auto* accelButton = makeRowButton(
        accelLabelText(),
        "按 A 或轻触切换加载线路：直连 / 镜像 / ECH（默认 ECH）",
        [accelTitleSlot]() {
            imageAcceleration() = static_cast<ImageAcceleration>(
                (static_cast<int>(imageAcceleration()) + 1) % 3);
            saveImageAccelerationPreference();
            if (*accelTitleSlot) {
                (*accelTitleSlot)->setText(
                    uiText("加载类型：") +
                    uiText(imageAcceleration() == ImageAcceleration::Direct    ? "直连"
                          : imageAcceleration() == ImageAcceleration::Mirror ? "镜像"
                                                                             : "ECH"));
            }
            brls::Logger::info("Image acceleration mode {}", imageAccelerationName());
        },
        &accelTitle, false);
    *accelTitleSlot = accelTitle;
    accelButton->setId("image-accel");
    root->addView(accelButton);

    static const int kCoverCacheOptions[] = {0, 20, 50, 100, 200};
    auto cacheLabelText = [](int mb) {
        return mb == 0 ? uiText("封面缓存：关闭")
                       : uiText("封面缓存：") + std::to_string(mb) + " MB";
    };
    auto cacheTitleSlot = std::make_shared<brls::Label*>(nullptr);
    brls::Label* cacheTitle = nullptr;
    auto* cacheButton = makeRowButton(
        cacheLabelText(LocalStore::instance().coverCacheSizeMb()),
        "按 A 或轻触切换内存缓存上限：0 / 20 / 50 / 100 / 200 MB",
        [cacheTitleSlot, cacheLabelText]() {
            int current = LocalStore::instance().coverCacheSizeMb();
            int index = 0;
            for (int i = 0; i < static_cast<int>(sizeof(kCoverCacheOptions) /
                                                   sizeof(kCoverCacheOptions[0])); ++i)
                if (kCoverCacheOptions[i] == current) index = i;
            const int next = kCoverCacheOptions[(index + 1) % 5];
            LocalStore::instance().setCoverCacheSizeMb(next);
            ImageLoader::instance().setCacheCapacityMb(next);
            MpvCore::instance().setCacheBudgetMb(next);
            if (*cacheTitleSlot) (*cacheTitleSlot)->setText(cacheLabelText(next));
            brls::Logger::info("Cover cache setting={}MB", next);
        }, &cacheTitle, false);
    *cacheTitleSlot = cacheTitle;
    cacheButton->setId("cover-cache");
    root->addView(cacheButton);

    // 播放与弹幕分组
    root->addView(makeSectionHeading(settingsSectionTitle(2)));
    auto* playerSettingsButton = makeRowButton(
        "播放与弹幕设置",
        "静音 / 弹幕样式与源 / 跳过片尾",
        []() {
            brls::Application::pushActivity(new PlayerSettingsActivity());
        },
        nullptr, true);
    playerSettingsButton->setId("player-settings");
    root->addView(playerSettingsButton);

    // 应用分组
    root->addView(makeSectionHeading(settingsSectionTitle(3)));
    auto* logButton = makeRowButton(
        "运行日志",
        "查看、按级别过滤并导出 last-run.log 运行日志",
        []() {
            brls::Application::pushActivity(new LogActivity());
        },
        nullptr, true);
    logButton->setId("app-log");
    root->addView(logButton);

    auto* aboutButton = makeRowButton(
        "关于 KazumiNX",
        "作者官网、源/参考项目、开源许可证与第三方组件",
        []() { brls::Application::pushActivity(new AboutActivity()); });
    aboutButton->setId("about-info");
    root->addView(aboutButton);

    // Bangumi personal-access-token authorization. The token is verified with
    // GET /v0/me before it is saved locally; no token is bundled in the app.
    root->addView(makeSectionHeading("Bangumi 账号"));
    const std::string bangumiName = LocalStore::instance().bangumiUsername();
    const bool bangumiSignedIn = !LocalStore::instance().bangumiAccessToken().empty();
    const std::string currentAuthTitle =
        bangumiSignedIn ? uiText("Bangumi 账号：") + bangumiName
                        : uiText("Bangumi 账号：未授权");
    auto authTitleSlot = std::make_shared<brls::Label*>(nullptr);
    brls::Label* authTitle = nullptr;
    auto* bangumiAuth = makeRowButton(
        currentAuthTitle,
        bangumiSignedIn
            ? uiFormat("已授权 · UID {0} · 按 A 重新输入个人令牌{1}",
                       {std::to_string(LocalStore::instance().bangumiUserId()),
                        bangumiSyncSummary_.empty() ? std::string{}
                                                    : " · " + bangumiSyncSummary_})
            : uiText("按 A 输入个人访问令牌（Access Token）进行账号授权"),
        [this, authTitleSlot, currentAuthTitle]() {
            brls::Application::getImeManager()->openForText(
                [this, authTitleSlot, currentAuthTitle](std::string token) {
                    while (!token.empty() && std::isspace(static_cast<unsigned char>(token.front())))
                        token.erase(token.begin());
                    while (!token.empty() && std::isspace(static_cast<unsigned char>(token.back())))
                        token.pop_back();
                    if (token.empty()) return;
                    if (*authTitleSlot) (*authTitleSlot)->setText("Bangumi 账号：正在验证令牌...");
                    TaskWorker::instance().post(
                        [this, authTitleSlot, token, currentAuthTitle]() {
                        EchHttpClient http;
                        BangumiApi api(http);
                        auto me = api.fetchMe(token);
                        brls::sync([this, authTitleSlot, token, currentAuthTitle,
                                    me = std::move(me)]() {
                            if (me.ok()) {
                                const BangumiUser user = me.user;
                                if (*authTitleSlot) (*authTitleSlot)->setText(currentAuthTitle);
                                auto saveAuth = [this, token, user]() {
                                    LocalStore::instance().saveBangumiAuth(
                                        token, user.username, user.id);
                                    brls::Logger::info(
                                        "Bangumi authorization ok uid={} username={} profile={}",
                                        user.id, user.username,
                                        LocalStore::instance().currentProfileId());
                                    bangumiSyncAttempted_ = false;
                                    syncBangumiFavoritesNow();
                                    rebuildForTheme("bangumi-auth");
                                };
                                const std::string activeProfileId =
                                    LocalStore::instance().currentProfileId();
                                std::string duplicateProfile;
                                if (user.id > 0) {
                                    for (const auto& summary :
                                         LocalStore::instance().profileSummaries()) {
                                        if (summary.profile.id != activeProfileId &&
                                            summary.signedIn &&
                                            summary.bangumiUserId == user.id) {
                                            duplicateProfile = summary.profile.name.empty()
                                                                   ? summary.profile.id
                                                                   : summary.profile.name;
                                            break;
                                        }
                                    }
                                }
                                if (!duplicateProfile.empty()) {
                                    auto* dialog = new brls::Dialog(uiFormat(
                                        "该 Bangumi 账号已绑定到本地档案「{0}」。继续会把同一账号保存到当前档案。",
                                        {duplicateProfile}));
                                    dialog->addButton(uiText("取消"), []() {});
                                    dialog->addButton(uiText("仍然绑定"),
                                                      [saveAuth]() { saveAuth(); });
                                    dialog->open();
                                    return;
                                }
                                saveAuth();
                            } else {
                                if (*authTitleSlot) (*authTitleSlot)->setText("Bangumi 账号：授权失败");
                                auto* dialog = new brls::Dialog(
                                    uiText("Bangumi 授权失败：") + me.error + "\n\n" +
                                    uiText("请在浏览器登录 bgm.tv，到 next.bgm.tv/demo/access-token 创建个人令牌后重试。"));
                                dialog->addButton(uiText("关闭"), []() {});
                                dialog->open();
                            }
                        });
                    });
                },
                uiText("Bangumi 账号授权"), uiText("粘贴 Access Token（仅保存在本机）"), 256, "");
        },
        &authTitle, false);
    *authTitleSlot = authTitle;
    bangumiAuth->setId("bangumi-auth");
    root->addView(bangumiAuth);

    if (bangumiSignedIn) {
        auto* logoutBangumi = makeRowButton(
            "退出 Bangumi 授权", "清除本机保存的访问令牌与账号信息", [this]() {
                LocalStore::instance().clearBangumiAuth();
                brls::sync([this]() { rebuildForTheme("bangumi-auth"); });
            }, nullptr, false);
        logoutBangumi->setId("bangumi-logout");
        root->addView(logoutBangumi);
    }

    auto* ruleManagerButton = makeRowButton(
        "视频源规则管理",
        "在线更新 KazumiRules / 导入 SD 卡规则 / 从链接导入自定义规则",
        []() { brls::Application::pushActivity(new RuleManagerActivity()); },
        nullptr, true);
    ruleManagerButton->setId("rule-manager");
    root->addView(ruleManagerButton);

    root->addView(makeRowButton(
        "退出 KazumiNX",
        "返回主菜单 / hbmenu",
        []() { brls::Application::quit(); },
        nullptr, false));
    brls::Logger::info("Settings sections rendered: {} / {} / {} / {}",
                       settingsSectionTitle(0), settingsSectionTitle(1),
                       settingsSectionTitle(2), settingsSectionTitle(3));

    scroll->setContentView(root);
    return scroll;
}

void MainActivity::rebuildForTheme(const std::string& focusId) {
    restoreTab_ = activeTab_;
    brls::View* newRoot = createContentView();
    if (!newRoot) return;
    // Build all new-theme views first, then move focus while the old tree is
    // still alive (setContentView deletes it). Returning to the theme toggle
    // keeps the user's place on the 「我的」 page.
    brls::View* focusTarget = newRoot->getView(focusId);
    brls::Application::giveFocus(focusTarget ? focusTarget : newRoot);
    this->setContentView(newRoot);
    this->onContentAvailable();
    if (focusTarget) {
        // Defer focus centering until after the first layout pass; calling
        // getFrame() before layout yields 0x0 rects and previously scrolled the
        // new ScrollingFrame all the way to offset=2000.
        brls::Application::giveFocus(focusTarget);
        brls::sync([this, focusId]() {
            brls::View* content = this->getContentView();
            brls::View* target = content ? content->getView(focusId) : nullptr;
            if (!target) return;
            for (brls::View* parent = target; parent; parent = parent->getParent()) {
                if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                    scroll->setContentOffsetY(0.0f, false);
                    break;
                }
            }
            brls::Application::giveFocus(target);
        });
    }
    restoreTab_ = -1;
    brls::Logger::info("Theme UI rebuilt mode={} tab={} focus={}", themeMode(), activeTab_,
                       focusId);
}

void MainActivity::updateCalendarFavoritesToggle() {
    if (!calendarFavoritesToggle_) return;
    const bool active = calendarFavoritesOnly_;
    calendarFavoritesToggle_->setBackgroundColor(active ? accentColor() : surfaceRaisedColor());
    calendarFavoritesToggle_->setBorderColor(active ? accentColor() : surfaceRaisedColor());
    if (calendarFavoritesToggleLabel_) {
        calendarFavoritesToggleLabel_->setTextColor(active ? onAccentColor() : primaryTextColor());
    }
    if (calendarFavoritesToggleIcon_) {
        calendarFavoritesToggleIcon_->setText(
            icons::utf8(active ? icons::kStar : icons::kStarBorder));
        calendarFavoritesToggleIcon_->setTextColor(active ? onAccentColor()
                                                         : primaryTextColor());
    }
}

void MainActivity::renderCalendarDayBar() {
    if (!calendarDayBar_) return;
    if (calendarDayBoxes_.empty()) {
        for (int day = 0; day < 7; ++day) {
            auto* chip = new brls::Box();
            chip->setId("calendar-day-" + std::to_string(day));
            chip->setPadding(material::chipPaddingV, material::chipPaddingH,
                             material::chipPaddingV, material::chipPaddingH);
            chip->setMarginRight(material::chipMarginRight);
            chip->setCornerRadius(material::chipRadius);
            chip->setHighlightCornerRadius(material::chipRadius);
            chip->setBorderColor(surfaceRaisedColor());
            chip->setBorderThickness(1.0f);
            chip->setFocusable(true);
            chip->setHideHighlightBackground(true);
            auto* label = new LocalizedLabel();
            label->setFontSize(material::optionChipFontSize);
            chip->addView(label);
            const int captured = day;
            chip->registerClickAction([this, captured](brls::View*) {
                if (calendarSelectedDay_ != captured) {
                    calendarSelectedDay_ = captured;
                    renderCalendarDayBar();
                    renderCalendarDay();
                }
                return true;
            });
            enableTouchTap(chip);
            calendarDayBar_->addView(chip);
            calendarDayBoxes_.push_back(chip);
            calendarDayLabels_.push_back(label);
        }
    }
    for (int day = 0; day < 7 && day < static_cast<int>(calendarDayBoxes_.size()); ++day) {
        const bool active = day == calendarSelectedDay_;
        calendarDayBoxes_[day]->setBackgroundColor(active ? accentColor() : surfaceRaisedColor());
        calendarDayBoxes_[day]->setBorderColor(active ? accentColor() : surfaceRaisedColor());
        calendarDayLabels_[day]->setTextColor(active ? onAccentColor() : primaryTextColor());
        std::string text = weekdayLabel(day);
        if (!calendarDays_.empty() && day < static_cast<int>(calendarDays_.size())) {
            size_t count = calendarDays_[day].size();
            if (calendarFavoritesOnly_) {
                count = filterTimelineItems(calendarDays_[day], true,
                                            LocalStore::instance().favorites())
                            .size();
            }
            text += " " + std::to_string(count);
        }
        calendarDayLabels_[day]->setText(text);
    }
}

void MainActivity::renderCalendarDay() {
    if (!calendarListBox_ || !calendarStatusLabel_ || !calendarAlive_) return;
    calendarListBox_->clearViews();
    if (calendarDays_.empty()) return;
    const int day = calendarSelectedDay_ < 0 ? todayWeekdayIndex() : calendarSelectedDay_;
    static const std::vector<BangumiItem> kEmptyDay;
    const auto& allItems =
        day < static_cast<int>(calendarDays_.size()) ? calendarDays_[day] : kEmptyDay;
    const auto items = filterTimelineItems(allItems, calendarFavoritesOnly_,
                                           LocalStore::instance().favorites());
    for (const auto& item : items) {
        const std::string meta = weekdayLabel(day) + " | Bangumi #" + std::to_string(item.id) +
                                 " | " + ratingLabel(item.ratingScore);
        calendarListBox_->addView(makeBangumiCard(
            item, meta, calendarAlive_, [item]() {
                brls::Application::pushActivity(new DetailActivity(item));
            }));
    }
    if (items.empty()) {
        if (calendarFavoritesOnly_ && !allItems.empty()) {
            const std::string dayPrefix =
                (day == todayWeekdayIndex()) ? uiText("今天")
                                             : (uiText("本周") + weekdayLabel(day));
            calendarStatusLabel_->setText(
                uiFormat("{0}没有已追番剧 · 可选其它日期或关闭「只看追番」", {dayPrefix}));
        } else {
            calendarStatusLabel_->setText("这一天暂时没有放送番剧");
        }
    } else {
        const std::string dayPrefix =
            (day == todayWeekdayIndex()) ? uiText("今天") : (uiText("本周") + weekdayLabel(day));
        calendarStatusLabel_->setText(uiFormat(
            "{0}共 {1}{2}",
            {dayPrefix, std::to_string(items.size()),
             calendarFavoritesOnly_ ? uiText(" 部已追番剧 · 选日期按 A 切换")
                                    : uiText(" 部番剧 · 选日期按 A 切换")}));
    }
}

void MainActivity::refreshCalendar() {
    if (calendarStatusLabel_) {
        calendarStatusLabel_->setText("正在加载 Bangumi 每日放送...");
    }
    auto alive = calendarAlive_;
    if (!alive) return;
    TaskWorker::instance().post([this, alive]() {
        if (!*alive) return;
        CurlHttpClient http;
        BangumiApi api(http);
        auto res = api.fetchCalendar();
        brls::sync([this, alive, res = std::move(res)]() mutable {
            if (!*alive || !calendarStatusLabel_ || !calendarListBox_) return;
            if (!res.ok()) {
                brls::Logger::warning("Bangumi calendar failed: {}", res.error);
                calendarStatusLabel_->setText("暂时无法加载时间表，请点「刷新时间表」重试");
                return;
            }
            calendarDays_ = std::move(res.days);
            if (calendarDays_.size() < 7) calendarDays_.resize(7);
            if (calendarSelectedDay_ < 0) calendarSelectedDay_ = todayWeekdayIndex();
            renderCalendarDayBar();
            renderCalendarDay();
        });
    });
}

void MainActivity::renderTrendingTagBar() {
    if (!trendingTagBar_) return;
    constexpr int kTagSlots = 6;
    constexpr int kTotalSlots = kTagSlots + 1;
    constexpr int kTagPages = 3;
    const int tagCount = static_cast<int>(sizeof(kPopularTags) / sizeof(kPopularTags[0]));
    if (static_cast<int>(trendingTagBoxes_.size()) != kTotalSlots) {
        trendingTagBar_->clearViews();
        trendingTagBoxes_.clear();
        trendingTagLabels_.clear();
        for (int i = 0; i < kTotalSlots; ++i) {
            auto* chip = new brls::Box();
            chip->setId(i == kTagSlots ? "popular-tag-more" : "popular-tag-" + std::to_string(i));
            chip->setPadding(material::chipPaddingV, material::chipPaddingH,
                             material::chipPaddingV, material::chipPaddingH);
            chip->setMarginRight(material::chipMarginRight);
            chip->setCornerRadius(material::chipRadius);
            chip->setHighlightCornerRadius(material::chipRadius);
            chip->setBorderColor(outlineColor());
            chip->setBorderThickness(1.0f);
            chip->setFocusable(true);
            chip->setHideHighlightBackground(true);
            auto* label = new LocalizedLabel();
            label->setFontSize(typography::kBodyMedium);
            chip->addView(label);
            const int captured = i;
            chip->registerClickAction([this, captured](brls::View*) {
                if (captured == kTagSlots) {
                    trendingTagPage_ = (trendingTagPage_ + 1) % kTagPages;
                    renderTrendingTagBar();
                    return true;
                }
                const int index = trendingTagPage_ * kTagSlots + captured;
                if (index < static_cast<int>(sizeof(kPopularTags) / sizeof(kPopularTags[0])) &&
                    trendingTagIndex_ != index) {
                    trendingTagIndex_ = index;
                    renderTrendingTagBar();
                    refreshTrending();
                }
                return true;
            });
            enableTouchTap(chip);
            trendingTagBar_->addView(chip);
            trendingTagBoxes_.push_back(chip);
            trendingTagLabels_.push_back(label);
        }
    }
    for (int slot = 0; slot < kTotalSlots; ++slot) {
        brls::Box* chip = trendingTagBoxes_[slot];
        brls::Label* label = trendingTagLabels_[slot];
        if (slot == kTagSlots) {
            chip->setVisibility(brls::Visibility::VISIBLE);
            chip->setFocusable(true);
            chip->setBackgroundColor(surfaceRaisedColor());
            label->setTextColor(primaryTextColor());
            // Use glyphs available in the Switch shared CJK font. U+25B8/U+21BA
            // rendered as box-with-X .notdef glyphs in the real UI.
            label->setText(trendingTagPage_ == kTagPages - 1 ? "回到热门" : "更多 >");
            continue;
        }
        const int index = trendingTagPage_ * kTagSlots + slot;
        const bool valid = index < tagCount;
        chip->setVisibility(valid ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
        chip->setFocusable(valid);
        if (!valid) {
            label->setText("");
            continue;
        }
        const bool active = index == trendingTagIndex_;
        chip->setBackgroundColor(active ? accentColor() : surfaceRaisedColor());
        chip->setBorderColor(active ? accentColor() : surfaceRaisedColor());
        label->setTextColor(active ? onAccentColor() : primaryTextColor());
        label->setText(kPopularTags[index]);
    }
}

void MainActivity::renderTrendingList() {
    if (!trendingListBox_ || !trendingAlive_) return;
    trendingListBox_->clearViews();
    brls::Box* row = nullptr;
    const int columns = posterGridColumns(static_cast<int>(brls::Application::windowWidth));
    for (size_t i = 0; i < trendingItems_.size(); ++i) {
        if (i % columns == 0) {
            row = new brls::Box(brls::Axis::ROW);
            trendingListBox_->addView(row);
        }
        row->addView(makePosterCard(trendingItems_[i], trendingAlive_));
    }
}

void MainActivity::appendTrendingItems(size_t startIndex) {
    if (!trendingListBox_ || !trendingAlive_) return;
    brls::Box* row = nullptr;
    const int columns = posterGridColumns(static_cast<int>(brls::Application::windowWidth));
    if (startIndex > 0 && startIndex % columns != 0 &&
        !trendingListBox_->getChildren().empty()) {
        row = static_cast<brls::Box*>(trendingListBox_->getChildren().back());
    }
    for (size_t i = startIndex; i < trendingItems_.size(); ++i) {
        if (!row) {
            row = new brls::Box(brls::Axis::ROW);
            trendingListBox_->addView(row);
        }
        row->addView(makePosterCard(trendingItems_[i], trendingAlive_));
        if ((i + 1) % columns == 0) row = nullptr;
    }
}

void MainActivity::refreshTrending(bool append) {
    if (append && (trendingLoading_ || !trendingHasMore_)) return;
    auto alive = trendingAlive_;
    if (!alive) return;
    const int generation = ++trendingRequestGeneration_;
    const std::string tag = (trendingTagIndex_ > 0 &&
                             trendingTagIndex_ < static_cast<int>(sizeof(kPopularTags) / sizeof(kPopularTags[0])))
                                ? kPopularTags[trendingTagIndex_]
                                : "";
    const int offset = append ? trendingOffset_ : 0;
    if (!append) {
        trendingItems_.clear();
        trendingOffset_ = 0;
        trendingHasMore_ = false;
        if (trendingListBox_) trendingListBox_->clearViews();
    }
    trendingLoading_ = true;
    setLoadMoreVisible(trendingMoreButton_, "trending-load-more", false);
    if (trendingStatusLabel_) {
        trendingStatusLabel_->setText(
            append ? "正在加载更多热门番剧..."
                   : (tag.empty() ? "正在加载 Bangumi 热门番剧..."
                                  : uiFormat("正在加载「{0}」分类番剧...", {tag})));
    }
    TaskWorker::instance().post([this, alive, generation, tag, append, offset]() {
        if (!*alive) return;
        CurlHttpClient http;
        BangumiApi api(http);
        auto res = api.fetchTrending(20, tag, offset);
        brls::sync([this, alive, generation, tag, append, offset,
                    res = std::move(res)]() mutable {
            if (!*alive || generation != trendingRequestGeneration_ || !trendingListBox_ ||
                !trendingStatusLabel_) {
                return;
            }
            trendingLoading_ = false;
            if (!res.ok()) {
                brls::Logger::warning("Bangumi trending failed: {}", res.error);
                trendingStatusLabel_->setText(
                    append ? "加载更多失败，请再次点「加载更多」重试"
                           : "暂时无法加载热门番剧，请点「刷新」重试");
                setLoadMoreVisible(trendingMoreButton_, "trending-load-more",
                                   append && trendingHasMore_);
                return;
            }
            const size_t got = res.items.size();
            int firstNewId = 0;
            const size_t oldCount = trendingItems_.size();
            if (append) {
                for (auto& item : res.items) {
                    bool duplicate = false;
                    for (const auto& old : trendingItems_) {
                        if (old.id == item.id) {
                            duplicate = true;
                            break;
                        }
                    }
                    if (!duplicate) {
                        if (firstNewId == 0) firstNewId = item.id;
                        trendingItems_.push_back(std::move(item));
                    }
                }
                trendingOffset_ += static_cast<int>(got);
            } else {
                trendingItems_ = std::move(res.items);
                trendingOffset_ = static_cast<int>(got);
            }
            trendingHasMore_ = got >= 20;
            if (append) {
                appendTrendingItems(oldCount);
            } else {
                renderTrendingList();
            }

            if (append && firstNewId > 0) {
                // Let the new row participate in layout first, then bring it
                // into view and move focus there so the natural-scroll focus
                // guard does not bounce focus back to the ScrollingFrame.
                auto focusAlive = alive;
                brls::sync([this, focusAlive, firstNewId]() {
                    if (!*focusAlive || !trendingScroll_ || !trendingListBox_) return;
                    trendingScroll_->setContentOffsetY(100000.0f, false);
                    brls::View* focusTarget =
                        trendingListBox_->getView("subject-" + std::to_string(firstNewId));
                    if (focusTarget) brls::Application::giveFocus(focusTarget);
                });
            }
            setLoadMoreVisible(trendingMoreButton_, "trending-load-more",
                               trendingHasMore_ && !trendingItems_.empty());

            if (trendingItems_.empty()) {
                trendingStatusLabel_->setText(tag.empty() ? "暂时没有热门番剧，请稍后重试"
                                                          : uiFormat("「{0}」分类暂时没有番剧", {tag}));
                return;
            }
            if (!tag.empty()) {
                trendingStatusLabel_->setText(uiFormat("「{0}」分类已加载 {1} 部番剧",
                                                       {tag, std::to_string(trendingItems_.size())}));
                if (!append) {
                    brls::Logger::info("Popular tag '{}' loaded {} items", tag, got);
                }
            } else if (append) {
                trendingStatusLabel_->setText(
                    uiFormat("已加载更多，共 {0} 部", {std::to_string(trendingItems_.size())}));
                brls::Logger::info("Trending load more offset={} got={} total={}",
                                   offset, got, trendingItems_.size());
            } else {
                trendingStatusLabel_->setText(
                    uiFormat("已加载 {0} 部热门番剧", {std::to_string(trendingItems_.size())}));
            }
        });
    });
}

}  // namespace kazumi
