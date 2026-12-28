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

struct ProfileEntry {
    std::string id;
    std::string name;
};

struct ProfileSummary {
    ProfileEntry profile;
    std::string bangumiUsername;
    int bangumiUserId = 0;
    bool signedIn = false;
    bool dataOk = true;
    bool lastUsed = false;
};

// Profile ids are directory names, so accept only the safe ASCII subset used
// by generated ids. Display names are sanitized separately and may contain
// arbitrary printable Unicode text.
bool isValidProfileId(const std::string& id);
std::string sanitizeProfileName(const std::string& name);

struct PlayerPreferences {
    double volume = 100.0;
    bool muted = false;
    double danmakuOpacity = 1.0;
    double danmakuSpeed = 1.0;
    double danmakuFontScale = 1.0;
    double danmakuArea = 0.75;
    double brightness = 1.0;
    int danmakuSourceMode = 0;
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
    // Startup split: load device-wide settings and the profile index/migration
    // without reading any account's profile data.
    bool loadSettings();
    // Called once after the startup profile has been selected. Loading a
    // profile never changes device-wide settings.
    bool loadProfile(const std::string& profileId);
    // loadProfile + persist lastUsed. No runtime profile switching is exposed
    // through the UI; this is called by the startup/profile picker only.
    bool activateProfile(const std::string& profileId);
    // Switch system-account entry point: creates the account's own profile on
    // first use, syncs its display name with the system nickname, loads it and
    // records it as last used.
    bool activateSystemProfile(const std::string& profileId, const std::string& displayName);
    // One-time migration for an installation created before Switch accounts
    // were the profile identity. Only a lone legacy profile is adopted.
    bool migrateLegacyProfileToSystemAccount(const std::string& profileId,
                                             const std::string& displayName);
    // Automatic one-time migration of old app-local profiles to matching
    // Switch system accounts (nickname match, or the lone legacy profile to
    // the preferred/only account). Returns the number of profiles moved.
    size_t migrateLegacyProfilesToSystemAccounts(const std::vector<ProfileEntry>& accounts,
                                                 const std::string& preferredAccountId);
    bool save() const;

    [[nodiscard]] std::vector<ProfileEntry> profiles() const;
    [[nodiscard]] std::vector<ProfileSummary> profileSummaries() const;
    // Next localized default name that is not already used by a profile.
    [[nodiscard]] std::string suggestProfileName() const;
    [[nodiscard]] std::string lastUsedProfileId() const;
    [[nodiscard]] std::string currentProfileId() const;
    bool createProfile(const std::string& displayName, std::string* createdId = nullptr,
                       std::string* error = nullptr);
    bool renameProfile(const std::string& profileId, const std::string& displayName,
                       std::string* error = nullptr);
    bool deleteProfile(const std::string& profileId, std::string* error = nullptr);
    [[nodiscard]] bool canDeleteProfile(const std::string& profileId) const;
    bool setLastUsedProfile(const std::string& profileId);
    [[nodiscard]] std::vector<std::string> startupNotices() const;
    void clearStartupNotices();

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
    // Split serializers. The profile serializer contains only the active
    // profile's account/user data; the settings serializer contains only
    // device-wide settings.
    [[nodiscard]] std::string settingsJsonString() const;
    [[nodiscard]] std::string profileJsonString() const;

private:
    void resetSettingsLocked();
    void resetProfileLocked();
    bool applySettingsJsonLocked(const std::string& text);
    bool applyProfileJsonLocked(const std::string& text);
    [[nodiscard]] std::string settingsJsonStringLocked() const;
    [[nodiscard]] std::string profileJsonStringLocked() const;
    bool saveLocked() const;
    bool saveProfilesIndexLocked();
    bool loadProfilesIndexLocked();
    bool writeProfileFileLocked(const std::string& profileId, const std::string& text,
                                std::string* error = nullptr) const;
    bool ensureStorageLayoutLocked();
    bool createFreshLayoutLocked();
    bool migrateLegacyLocked();
    bool recoverProfilesIndexLocked(bool indexWasCorrupt);
    std::string generateProfileIdLocked() const;
    void addNoticeLocked(const std::string& notice);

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
    std::vector<ProfileEntry> profiles_;
    std::string lastUsedProfileId_;
    std::string currentProfileId_;
    bool profileLoaded_ = false;
    std::vector<std::string> startupNotices_;
};

}  // namespace kazumi
