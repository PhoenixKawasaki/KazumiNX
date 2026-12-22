#pragma once

#include <borealis.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "core/bangumi.hpp"

namespace kazumi {

class IconLabel;

class MainActivity : public brls::Activity {
public:
    MainActivity() = default;
    ~MainActivity() override = default;

    brls::View* createContentView() override;
    void onContentAvailable() override {}
    void onResume() override;

private:
    int activeTab_ = 0;
    int restoreTab_ = -1;
    void rebuildForTheme(const std::string& focusId = "theme-toggle");
    void refreshCalendar();
    void updateCalendarFavoritesToggle();
    void renderCalendarDayBar();
    void renderCalendarDay();
    void refreshTrending(bool append = false);
    void renderTrendingList();
    void appendTrendingItems(size_t startIndex);
    void renderTrendingTagBar();
    void renderSearchHistory();
    void renderSearchResults();
    void performSearch(const std::string& keyword, bool append = false);
    void syncBangumiFavoritesNow();
    brls::View* buildCalendarTab();
    brls::View* buildTrendingTab();
    brls::View* buildSearchTab(const std::string& initialKeyword = {});
    brls::View* buildFavoritesTab();
    brls::View* buildProfileTab();

    // Calendar state (kept across tab rebuilds).
    int calendarSelectedDay_ = -1;
    std::vector<std::vector<BangumiItem>> calendarDays_;
    std::shared_ptr<std::atomic<bool>> calendarAlive_;
    brls::Box* calendarDayBar_ = nullptr;
    brls::Box* calendarFavoritesToggle_ = nullptr;
    brls::Label* calendarFavoritesToggleLabel_ = nullptr;
    IconLabel* calendarFavoritesToggleIcon_ = nullptr;
    std::vector<brls::Box*> calendarDayBoxes_;
    std::vector<brls::Label*> calendarDayLabels_;
    brls::Box* calendarListBox_ = nullptr;
    brls::Label* calendarStatusLabel_ = nullptr;

    std::shared_ptr<std::atomic<bool>> trendingAlive_;
    brls::Box* trendingListBox_ = nullptr;
    brls::ScrollingFrame* trendingScroll_ = nullptr;
    brls::Box* trendingTagBar_ = nullptr;
    brls::Label* trendingStatusLabel_ = nullptr;
    std::vector<brls::Box*> trendingTagBoxes_;
    std::vector<brls::Label*> trendingTagLabels_;
    std::vector<BangumiItem> trendingItems_;
    int trendingTagIndex_ = 0;
    int trendingTagPage_ = 0;
    int trendingRequestGeneration_ = 0;
    int trendingOffset_ = 0;
    bool trendingHasMore_ = false;
    bool trendingLoading_ = false;
    brls::View* trendingMoreButton_ = nullptr;
    bool calendarFavoritesOnly_ = false;

    // Search state (kept across tab rebuilds).
    std::string searchKeyword_;
    std::vector<BangumiItem> searchItems_;
    int searchOffset_ = 0;
    bool searchLoading_ = false;
    bool searchHasMore_ = false;
    int searchGeneration_ = 0;
    std::shared_ptr<std::atomic<bool>> searchAlive_;
    brls::Box* searchListBox_ = nullptr;
    brls::Box* searchHistoryBox_ = nullptr;
    brls::Label* searchStatusLabel_ = nullptr;
    brls::View* searchMoreButton_ = nullptr;
    bool bangumiSyncRunning_ = false;
    bool bangumiSyncAttempted_ = false;
    std::string bangumiSyncSummary_;
    // 1..5 = Bangumi collection buckets, 6 = local watch history.
    int favoritesSelectedCategory_ = 2;
    bool favoritesRefreshPending_ = false;
};

}  // namespace kazumi
