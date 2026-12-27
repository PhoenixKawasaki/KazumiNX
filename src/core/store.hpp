#pragma once

#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "core/bangumi.hpp"

namespace kazumi {

struct HistoryEntry {
    BangumiItem item;
    int episode = 1;
    std::string episodeTitle;
    double positionSec = 0.0;
};

struct PlayerPreferences {
    double volume = 100.0;
    bool muted = false;
    double danmakuOpacity = 1.0;
    double danmakuSpeed = 1.0;
    double danmakuFontScale = 1.0;
    double danmakuArea = 0.75;
    double brightness = 1.0;
    int danmakuSourceMode = 0;
    double skipIntroSec = 0.0;
    double skipOutroSec = 0.0;
};

struct SearchPreferences {
    std::string sort = "match";
    std::string tag;
    std::string tag2;
    // minScore/maxScore are inclusive rating bounds; zero means unbounded on
    // that side. yearFrom/yearTo are inclusive broadcast-year bounds.
    // minScore/year/rankMin/rankMax are the original persisted fields and are
    // still written for backwards compatibility with older builds.
    double minScore = 0.0;
    double maxScore = 0.0;
    int year = 0;
    int yearFrom = 0;
    int yearTo = 0;
    int rankMax = 0;
    int rankMin = 0;
    int weekday = 0;
    int weekday2 = 0;
};

class LocalStore {
public:
    static LocalStore& instance();

    explicit LocalStore(std::string filePath = "sdmc:/switch/KazumiNX/store.json");

    void load();
    bool save() const;

    [[nodiscard]] bool isFavorite(int bgmId) const;
    bool toggleFavorite(const BangumiItem& item);
    bool removeFavorite(int bgmId);
    [[nodiscard]] std::vector<BangumiItem> favorites() const;
    // Bangumi collection bucket: 1 wish, 2 doing, 3 done, 4 on-hold, 5 dropped.
    [[nodiscard]] int favoriteStatus(int bgmId) const;
    [[nodiscard]] long long favoriteUpdatedAt(int bgmId) const;
    // Durable local tombstone: survives restarts so an unfollowed item is not
    // resurrected by a stale cloud list. Cleared only by explicitly re-adding.
    [[nodiscard]] long long favoriteRemovedAt(int bgmId) const;
    bool setFavoriteStatus(int bgmId, int status, long long updatedAt = 0);

    void recordHistory(const HistoryEntry& entry);
    [[nodiscard]] std::vector<HistoryEntry> history() const;
    bool removeHistory(int bgmId);
    // Resume support: position is meaningful only for the same subject+episode.
    [[nodiscard]] double resumePosition(int bgmId, int episode) const;
    void updateHistoryPosition(int bgmId, int episode, double positionSec);

    // Per-subject manual source preference (Animeko-style remembered Web source).
    [[nodiscard]] std::string preferredRule(int bgmId) const;
    void setPreferredRule(int bgmId, const std::string& ruleName);

    [[nodiscard]] std::vector<std::string> searchHistory() const;
    void addSearchHistory(const std::string& keyword);
    void removeSearchHistory(const std::string& keyword);
    void clearSearchHistory();

    [[nodiscard]] PlayerPreferences playerPreferences() const;
    void savePlayerPreferences(const PlayerPreferences& preferences);
    [[nodiscard]] SearchPreferences searchPreferences() const;
    void saveSearchPreferences(const SearchPreferences& preferences);
    [[nodiscard]] int coverCacheSizeMb() const;
    void setCoverCacheSizeMb(int megabytes);
    [[nodiscard]] std::string uiLanguageCode() const;
    void setUiLanguageCode(const std::string& code);
    // Cache of English anime titles fetched from metadata sources, keyed by
    // Bangumi subject id. Display-only; source search still uses original names.
    [[nodiscard]] std::string englishTitle(int bgmId) const;
    void setEnglishTitle(int bgmId, const std::string& title);

    // Bangumi personal-access-token authorization (local only).
    [[nodiscard]] std::string bangumiAccessToken() const;
    [[nodiscard]] std::string bangumiUsername() const;
    [[nodiscard]] int bangumiUserId() const;
    void saveBangumiAuth(const std::string& accessToken, const std::string& username, int userId);
    void clearBangumiAuth();

    // Pure serialization helpers (host-testable)
    [[nodiscard]] std::string toJsonString() const;
    bool loadFromJsonString(const std::string& text);

private:
    std::string filePath_;
    mutable std::mutex mu_;
    std::vector<BangumiItem> favorites_;
    std::map<int, int> favoriteStatus_;
    std::map<int, long long> favoriteUpdatedAt_;
    std::map<int, long long> favoriteRemovedAt_;
    std::vector<HistoryEntry> history_;
    std::map<int, std::string> preferredRules_;
    std::map<int, std::string> englishTitles_;
    std::vector<std::string> searchHistory_;
    PlayerPreferences playerPrefs_;
    SearchPreferences searchPrefs_;
    int coverCacheMb_ = 50;
    std::string uiLanguage_ = "zh-Hans";
    std::string bangumiToken_;
    std::string bangumiUsername_;
    int bangumiUserId_ = 0;
    bool loaded_ = false;
};

}  // namespace kazumi
