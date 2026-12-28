#include "core/store.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <nlohmann/json.hpp>
#include <sstream>

#include "core/i18n.hpp"

namespace kazumi {
namespace {

using nlohmann::json;
constexpr size_t kMaxHistory = 50;

json itemToJson(const BangumiItem& it) {
    return json{
        {"id", it.id},
        {"name", it.name},
        {"nameCn", it.nameCn},
        {"airDate", it.airDate},
        {"rank", it.rank},
        {"ratingScore", it.ratingScore},
        {"coverUrl", it.coverUrl},
    };
}

BangumiItem itemFromJson(const json& j) {
    BangumiItem it;
    if (!j.is_object()) return it;
    if (j.contains("id") && j["id"].is_number_integer()) it.id = j["id"].get<int>();
    if (j.contains("name") && j["name"].is_string()) it.name = j["name"].get<std::string>();
    if (j.contains("nameCn") && j["nameCn"].is_string()) it.nameCn = j["nameCn"].get<std::string>();
    if (j.contains("airDate") && j["airDate"].is_string()) it.airDate = j["airDate"].get<std::string>();
    if (j.contains("rank") && j["rank"].is_number_integer()) it.rank = j["rank"].get<int>();
    if (j.contains("ratingScore") && j["ratingScore"].is_number()) it.ratingScore = j["ratingScore"].get<double>();
    if (j.contains("coverUrl") && j["coverUrl"].is_string()) it.coverUrl = j["coverUrl"].get<std::string>();
    return it;
}

std::map<int, std::string> preferredRulesFromJson(const json& root) {
    std::map<int, std::string> out;
    if (!root.contains("preferredRules") || !root["preferredRules"].is_object()) return out;
    for (auto it = root["preferredRules"].begin(); it != root["preferredRules"].end(); ++it) {
        if (!it.value().is_string() || it.value().get<std::string>().empty()) continue;
        try {
            const int id = std::stoi(it.key());
            if (id > 0) out[id] = it.value().get<std::string>();
        } catch (...) {
        }
    }
    return out;
}

PlayerPreferences playerPrefsFromJson(const json& root) {
    PlayerPreferences p;
    if (!root.contains("playerPrefs") || !root["playerPrefs"].is_object()) return p;
    const auto& j = root["playerPrefs"];
    if (j.contains("volume") && j["volume"].is_number()) {
        p.volume = std::clamp(j["volume"].get<double>(), 0.0, 100.0);
    }
    if (j.contains("muted") && j["muted"].is_boolean()) {
        p.muted = j["muted"].get<bool>();
    }
    if (j.contains("danmakuOpacity") && j["danmakuOpacity"].is_number()) {
        p.danmakuOpacity = std::clamp(j["danmakuOpacity"].get<double>(), 0.1, 1.0);
    }
    if (j.contains("danmakuSpeed") && j["danmakuSpeed"].is_number()) {
        const double v = j["danmakuSpeed"].get<double>();
        if (v > 0.0) p.danmakuSpeed = v;
    }
    if (j.contains("danmakuFontScale") && j["danmakuFontScale"].is_number()) {
        const double v = j["danmakuFontScale"].get<double>();
        if (v > 0.0) p.danmakuFontScale = std::clamp(v, 0.5, 1.75);
    }
    if (j.contains("danmakuArea") && j["danmakuArea"].is_number()) {
        p.danmakuArea = std::clamp(j["danmakuArea"].get<double>(), 0.25, 1.0);
    }
    if (j.contains("brightness") && j["brightness"].is_number()) {
        p.brightness = std::clamp(j["brightness"].get<double>(), 0.2, 1.0);
    }
    if (j.contains("danmakuSourceMode") && j["danmakuSourceMode"].is_number_integer()) {
        p.danmakuSourceMode = std::clamp(j["danmakuSourceMode"].get<int>(), 0, 2);
    }
    if (j.contains("skipOutroSec") && j["skipOutroSec"].is_number()) {
        p.skipOutroSec = std::clamp(j["skipOutroSec"].get<double>(), 0.0, 600.0);
    }
    return p;
}

SearchPreferences searchPrefsFromJson(const json& root) {
    SearchPreferences p;
    if (!root.contains("searchPrefs") || !root["searchPrefs"].is_object()) return p;
    const auto& j = root["searchPrefs"];
    if (j.contains("sort") && j["sort"].is_string()) {
        const std::string sort = j["sort"].get<std::string>();
        if (sort == "match" || sort == "heat" || sort == "rank" || sort == "score") {
            p.sort = sort;
        }
    }
    if (j.contains("tag") && j["tag"].is_string()) {
        p.tag = j["tag"].get<std::string>();
    }
    if (j.contains("tag2") && j["tag2"].is_string()) {
        p.tag2 = j["tag2"].get<std::string>();
    }
    if (j.contains("minScore") && j["minScore"].is_number()) {
        p.minScore = std::clamp(j["minScore"].get<double>(), 0.0, 10.0);
    }
    if (j.contains("maxScore") && j["maxScore"].is_number()) {
        p.maxScore = std::clamp(j["maxScore"].get<double>(), 0.0, 10.0);
    }
    if (j.contains("year") && j["year"].is_number_integer()) {
        p.year = std::max(0, j["year"].get<int>());
    }
    if (j.contains("yearFrom") && j["yearFrom"].is_number_integer()) {
        p.yearFrom = std::max(0, j["yearFrom"].get<int>());
    }
    if (j.contains("yearTo") && j["yearTo"].is_number_integer()) {
        p.yearTo = std::max(0, j["yearTo"].get<int>());
    }
    // Migrate the previous single-year filter into an inclusive [from,to].
    if (p.yearFrom == 0 && p.yearTo == 0 && p.year > 0) {
        p.yearFrom = p.yearTo = p.year;
    }
    if (j.contains("rankMax") && j["rankMax"].is_number_integer()) {
        p.rankMax = std::max(0, j["rankMax"].get<int>());
    }
    if (j.contains("rankMin") && j["rankMin"].is_number_integer()) {
        p.rankMin = std::max(0, j["rankMin"].get<int>());
    }
    if (j.contains("weekday") && j["weekday"].is_number_integer()) {
        p.weekday = std::clamp(j["weekday"].get<int>(), 0, 7);
    }
    if (j.contains("weekday2") && j["weekday2"].is_number_integer()) {
        p.weekday2 = std::clamp(j["weekday2"].get<int>(), 0, 7);
    }
    return p;
}

namespace fs = std::filesystem;

std::string defaultProfileName(size_t number) {
    return uiFormat("档案 {0}", {std::to_string(number)});
}

std::string storageBaseDir(const std::string& filePath) {
    if (filePath.empty()) return {};
    const fs::path path(filePath);
    if (!path.has_parent_path()) return ".";
    return path.parent_path().string();
}

std::string settingsPathFor(const std::string& filePath) {
    const std::string base = storageBaseDir(filePath);
    if (base.empty()) return {};
    return (fs::path(base) / "settings.json").string();
}

std::string profilesIndexPathFor(const std::string& filePath) {
    const std::string base = storageBaseDir(filePath);
    if (base.empty()) return {};
    return (fs::path(base) / "profiles.json").string();
}

std::string profilesDirFor(const std::string& filePath) {
    const std::string base = storageBaseDir(filePath);
    if (base.empty()) return {};
    return (fs::path(base) / "profiles").string();
}

std::string profileDirFor(const std::string& filePath, const std::string& id) {
    const std::string profiles = profilesDirFor(filePath);
    if (profiles.empty() || !isValidProfileId(id)) return {};
    return (fs::path(profiles) / id).string();
}

std::string profileStorePathFor(const std::string& filePath, const std::string& id) {
    const std::string dir = profileDirFor(filePath, id);
    if (dir.empty()) return {};
    return (fs::path(dir) / "store.json").string();
}

bool fileExists(const std::string& path) {
    if (path.empty()) return false;
    std::error_code ec;
    return fs::exists(path, ec) && !ec;
}

bool readTextFile(const std::string& path, std::string* out) {
    if (!out) return false;
    out->clear();
    if (path.empty()) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return false;
    std::ostringstream stream;
    stream << file.rdbuf();
    if (!file.good() && !file.eof()) return false;
    *out = stream.str();
    return true;
}

bool writeTextFileAtomic(const std::string& path, const std::string& text,
                         std::string* error = nullptr) {
    if (path.empty()) {
        if (error) *error = "empty path";
        return false;
    }
    std::error_code ec;
    const fs::path target(path);
    const fs::path parent = target.parent_path();
    if (!parent.empty()) {
        fs::create_directories(parent, ec);
        if (ec) {
            if (error) *error = "create directory failed";
            return false;
        }
    }
    const std::string temporary = path + ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            if (error) *error = "open temporary file failed";
            return false;
        }
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!file.good()) {
            if (error) *error = "write temporary file failed";
            return false;
        }
    }
    fs::rename(temporary, target, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(target, ignored);
        ec.clear();
        fs::rename(temporary, target, ec);
        if (ec) {
            fs::remove(temporary, ignored);
            if (error) *error = "replace file failed";
            return false;
        }
    }
    return true;
}

bool backupFile(const std::string& path) {
    if (!fileExists(path)) return false;
    for (int i = 0; i < 100; ++i) {
        const std::string candidate =
            i == 0 ? path + ".bak" : path + ".bak." + std::to_string(i);
        if (fileExists(candidate)) continue;
        std::error_code ec;
        fs::copy_file(path, candidate, fs::copy_options::none, ec);
        return !ec;
    }
    return false;
}

std::vector<ProfileEntry> scanProfileEntries(const std::string& filePath) {
    std::vector<ProfileEntry> entries;
    const std::string profiles = profilesDirFor(filePath);
    if (profiles.empty() || !fileExists(profiles)) return entries;
    std::vector<std::string> ids;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(profiles, ec)) {
        if (ec) break;
        if (!entry.is_directory(ec) || ec) {
            ec.clear();
            continue;
        }
        const std::string id = entry.path().filename().string();
        if (!isValidProfileId(id)) continue;
        if (!fs::is_regular_file(entry.path() / "store.json", ec) || ec) {
            ec.clear();
            continue;
        }
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    for (size_t i = 0; i < ids.size(); ++i) {
        entries.push_back(ProfileEntry{ids[i], defaultProfileName(i + 1)});
    }
    return entries;
}

// New-layout files are validated before their fields are applied. A known
// field with the wrong JSON type means the file is damaged, not merely old:
// silently falling back to an empty value could hide a truncated/corrupted
// profile and lose the evidence needed to recover it.
bool hasValidProfileFields(const json& root) {
    if (!root.is_object()) return false;
    auto stringField = [&root](const char* key) {
        return !root.contains(key) || root[key].is_string();
    };
    auto objectField = [&root](const char* key) {
        return !root.contains(key) || root[key].is_object();
    };
    auto arrayField = [&root](const char* key) {
        return !root.contains(key) || root[key].is_array();
    };
    auto integerField = [&root](const char* key) {
        return !root.contains(key) || root[key].is_number_integer();
    };
    return stringField("bangumiToken") &&
           stringField("bangumiUsername") &&
           integerField("bangumiUserId") &&
           arrayField("favorites") &&
           objectField("favoriteStatus") &&
           objectField("favoriteUpdatedAt") &&
           objectField("favoriteRemovedAt") &&
           arrayField("history") &&
           objectField("preferredRules") &&
           arrayField("searchHistory");
}

bool hasValidSettingsFields(const json& root) {
    if (!root.is_object()) return false;
    auto stringField = [&root](const char* key) {
        return !root.contains(key) || root[key].is_string();
    };
    auto objectField = [&root](const char* key) {
        return !root.contains(key) || root[key].is_object();
    };
    auto integerField = [&root](const char* key) {
        return !root.contains(key) || root[key].is_number_integer();
    };
    return objectField("playerPrefs") &&
           objectField("searchPrefs") &&
           integerField("coverCacheMb") &&
           stringField("uiLanguage") &&
           objectField("englishTitles");
}

}  // namespace

bool isValidProfileId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (const unsigned char c : id) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool digit = c >= '0' && c <= '9';
        if (!(letter || digit || c == '-' || c == '_')) return false;
    }
    return true;
}

std::string sanitizeProfileName(const std::string& name) {
    std::string out;
    out.reserve(std::min<size_t>(name.size(), 256));
    size_t codepoints = 0;
    bool pendingSpace = false;
    for (size_t i = 0; i < name.size() && codepoints < 64;) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            pendingSpace = !out.empty();
            ++i;
            continue;
        }
        if (c < 0x20 || c == 0x7F) {
            ++i;
            continue;
        }
        if (pendingSpace) {
            out.push_back(' ');
            pendingSpace = false;
        }
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
        } else {
            size_t length = 0;
            if ((c & 0xE0) == 0xC0) length = 2;
            else if ((c & 0xF0) == 0xE0) length = 3;
            else if ((c & 0xF8) == 0xF0) length = 4;
            else {
                ++i;
                continue;
            }
            if (i + length > name.size()) break;
            out.append(name, i, length);
            i += length;
        }
        ++codepoints;
    }
    return out;
}

LocalStore& LocalStore::instance() {
    static LocalStore s;
    return s;
}

LocalStore::LocalStore(std::string filePath) : filePath_(std::move(filePath)) {}

void LocalStore::load() {
    loadSettings();
    const auto entries = profiles();
    if (entries.empty()) return;
    std::string id = lastUsedProfileId();
    if (id.empty() || std::none_of(entries.begin(), entries.end(),
                                   [&id](const ProfileEntry& entry) { return entry.id == id; })) {
        id = entries.front().id;
    }
    activateProfile(id);
}

void LocalStore::resetSettingsLocked() {
    playerPrefs_ = PlayerPreferences{};
    searchPrefs_ = SearchPreferences{};
    coverCacheMb_ = 50;
    uiLanguage_ = "zh-Hans";
    englishTitles_.clear();
}

void LocalStore::resetProfileLocked() {
    favorites_.clear();
    favoriteStatus_.clear();
    favoriteUpdatedAt_.clear();
    favoriteRemovedAt_.clear();
    history_.clear();
    preferredRules_.clear();
    searchHistory_.clear();
    bangumiToken_.clear();
    bangumiUsername_.clear();
    bangumiUserId_ = 0;
}

void LocalStore::addNoticeLocked(const std::string& notice) {
    if (notice.empty()) return;
    if (std::find(startupNotices_.begin(), startupNotices_.end(), notice) ==
        startupNotices_.end()) {
        startupNotices_.push_back(notice);
    }
}

bool LocalStore::loadSettings() {
    std::lock_guard<std::mutex> lk(mu_);
    resetSettingsLocked();
    resetProfileLocked();
    profiles_.clear();
    lastUsedProfileId_.clear();
    currentProfileId_.clear();
    profileLoaded_ = false;
    startupNotices_.clear();
    loaded_ = true;

    if (storageBaseDir(filePath_).empty()) {
        profiles_.push_back(ProfileEntry{"default", defaultProfileName(1)});
        lastUsedProfileId_ = "default";
        return true;
    }

    const bool layoutOk = ensureStorageLayoutLocked();
    if (!layoutOk) addNoticeLocked("档案存储初始化失败，请检查 SD 卡");

    const std::string settingsPath = settingsPathFor(filePath_);
    if (fileExists(settingsPath)) {
        std::string settingsText;
        if (!readTextFile(settingsPath, &settingsText) ||
            !applySettingsJsonLocked(settingsText)) {
            backupFile(settingsPath);
            resetSettingsLocked();
            addNoticeLocked("全局设置损坏，已保留备份并使用默认设置");
            writeTextFileAtomic(settingsPath, settingsJsonStringLocked());
        }
    } else {
        writeTextFileAtomic(settingsPath, settingsJsonStringLocked());
    }

    const std::string indexPath = profilesIndexPathFor(filePath_);
    const bool indexExisted = fileExists(indexPath);
    if (!loadProfilesIndexLocked()) {
        if (indexExisted) backupFile(indexPath);
        if (!recoverProfilesIndexLocked(indexExisted)) {
            profiles_.clear();
            profiles_.push_back(ProfileEntry{"default", defaultProfileName(1)});
            lastUsedProfileId_ = "default";
            addNoticeLocked("档案存储初始化失败，请检查 SD 卡");
        }
    }
    if (profiles_.empty()) {
        profiles_.push_back(ProfileEntry{"default", defaultProfileName(1)});
        if (lastUsedProfileId_.empty()) lastUsedProfileId_ = profiles_.front().id;
        saveProfilesIndexLocked();
    }
    return true;
}

bool LocalStore::loadProfile(const std::string& profileId) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!isValidProfileId(profileId)) return false;
    const auto entry = std::find_if(profiles_.begin(), profiles_.end(),
                                    [&profileId](const ProfileEntry& item) {
                                        return item.id == profileId;
                                    });
    if (entry == profiles_.end()) return false;
    resetProfileLocked();
    currentProfileId_ = profileId;
    profileLoaded_ = true;
    if (storageBaseDir(filePath_).empty()) return true;
    const std::string path = profileStorePathFor(filePath_, profileId);
    if (!fileExists(path)) {
        addNoticeLocked("档案数据缺失，已使用空档案");
        return true;
    }
    std::string text;
    if (!readTextFile(path, &text)) {
        addNoticeLocked("档案数据读取失败，已保留原文件并使用空档案");
        return true;
    }
    if (!applyProfileJsonLocked(text)) {
        backupFile(path);
        resetProfileLocked();
        addNoticeLocked("档案数据损坏，已保留备份并使用空档案");
    }
    return true;
}

bool LocalStore::activateProfile(const std::string& profileId) {
    if (!loadProfile(profileId)) return false;
    setLastUsedProfile(profileId);
    return true;
}

bool LocalStore::activateSystemProfile(const std::string& profileId,
                                       const std::string& displayName) {
    if (!isValidProfileId(profileId)) return false;
    const std::string clean = sanitizeProfileName(displayName);
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto entry = std::find_if(profiles_.begin(), profiles_.end(),
                                  [&profileId](const ProfileEntry& item) {
                                      return item.id == profileId;
                                  });
        if (entry == profiles_.end()) {
            const std::string name =
                clean.empty() ? defaultProfileName(profiles_.size() + 1) : clean;
            std::string error;
            if (!writeProfileFileLocked(profileId, LocalStore("").profileJsonString(), &error))
                return false;
            profiles_.push_back(ProfileEntry{profileId, name});
            if (!saveProfilesIndexLocked()) {
                profiles_.pop_back();
                std::error_code ignored;
                fs::remove_all(profileDirFor(filePath_, profileId), ignored);
                return false;
            }
        } else if (!clean.empty() && entry->name != clean) {
            const std::string oldName = entry->name;
            entry->name = clean;
            if (!saveProfilesIndexLocked()) entry->name = oldName;
        }
    }
    return activateProfile(profileId);
}

bool LocalStore::migrateLegacyProfileToSystemAccount(const std::string& profileId,
                                                     const std::string& displayName) {
    if (!isValidProfileId(profileId) || profileId.rfind("nx-", 0) != 0) return false;
    std::lock_guard<std::mutex> lk(mu_);
    if (profiles_.size() != 1) return false;
    const ProfileEntry legacy = profiles_.front();
    if (legacy.id.rfind("nx-", 0) == 0) return false;
    if (profileId == legacy.id) return false;
    const std::string oldDir = profileDirFor(filePath_, legacy.id);
    const std::string newDir = profileDirFor(filePath_, profileId);
    if (oldDir.empty() || newDir.empty()) return false;
    if (fileExists(profileDirFor(filePath_, profileId))) return false;
    std::error_code ec;
    fs::rename(oldDir, newDir, ec);
    if (ec) {
        ec.clear();
        std::string text;
        if (!readTextFile(profileStorePathFor(filePath_, legacy.id), &text)) return false;
        if (!writeTextFileAtomic(profileStorePathFor(filePath_, profileId), text, nullptr))
            return false;
        fs::remove_all(oldDir, ec);
    }
    const std::string clean = sanitizeProfileName(displayName);
    profiles_ = {ProfileEntry{profileId, clean.empty() ? legacy.name : clean}};
    if (lastUsedProfileId_ == legacy.id || lastUsedProfileId_.empty())
        lastUsedProfileId_ = profileId;
    currentProfileId_.clear();
    profileLoaded_ = false;
    if (!saveProfilesIndexLocked()) {
        addNoticeLocked("旧版本地档案迁移失败");
        return false;
    }
    addNoticeLocked("已将旧版本地档案迁移到当前 Switch 账户");
    return true;
}

size_t LocalStore::migrateLegacyProfilesToSystemAccounts(
    const std::vector<ProfileEntry>& accounts, const std::string& preferredAccountId) {
    std::lock_guard<std::mutex> lk(mu_);
    auto isSystemId = [](const std::string& id) { return id.rfind("nx-", 0) == 0; };
    auto hasEntry = [this](const std::string& id) {
        return std::any_of(profiles_.begin(), profiles_.end(),
                           [&id](const ProfileEntry& entry) { return entry.id == id; });
    };
    auto lowerAscii = [](std::string text) {
        for (char& ch : text) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        return text;
    };
    auto moveLegacy = [this, &isSystemId](std::string legacyId, const ProfileEntry& account) {
        if (isSystemId(legacyId) || account.id.rfind("nx-", 0) != 0) return false;
        if (profileDirFor(filePath_, legacyId).empty() || profileDirFor(filePath_, account.id).empty())
            return false;
        if (fileExists(profileDirFor(filePath_, account.id))) return false;
        std::error_code ec;
        fs::rename(profileDirFor(filePath_, legacyId), profileDirFor(filePath_, account.id), ec);
        if (ec) {
            ec.clear();
            std::string text;
            if (!readTextFile(profileStorePathFor(filePath_, legacyId), &text)) return false;
            if (!writeTextFileAtomic(profileStorePathFor(filePath_, account.id), text, nullptr))
                return false;
            fs::remove_all(profileDirFor(filePath_, legacyId), ec);
        }
        auto entry = std::find_if(profiles_.begin(), profiles_.end(),
                                  [&legacyId](const ProfileEntry& item) {
                                      return item.id == legacyId;
                                  });
        if (entry == profiles_.end()) return false;
        entry->id = account.id;
        const std::string clean = sanitizeProfileName(account.name);
        if (!clean.empty()) entry->name = clean;
        if (lastUsedProfileId_ == legacyId) lastUsedProfileId_ = account.id;
        return true;
    };

    size_t moved = 0;
    size_t initialLegacyCount = 0;
    for (const auto& entry : profiles_) {
        if (!isSystemId(entry.id)) ++initialLegacyCount;
    }
    // 1) Exact (case-insensitive) nickname match is unambiguous and keeps a
    //    user's previous login on the Switch account with the same name.
    for (const auto& account : accounts) {
        if (account.id.rfind("nx-", 0) != 0 || hasEntry(account.id)) continue;
        const std::string wanted = lowerAscii(sanitizeProfileName(account.name));
        if (wanted.empty()) continue;
        std::vector<ProfileEntry*> matches;
        for (auto& entry : profiles_) {
            if (!isSystemId(entry.id) && lowerAscii(sanitizeProfileName(entry.name)) == wanted)
                matches.push_back(&entry);
        }
        if (matches.size() == 1 && moveLegacy(matches.front()->id, account)) ++moved;
    }
    // 2) A lone remaining legacy profile goes to the preferred account, or to
    //    the only account when there is just one.
    std::vector<std::string> legacyIds;
    for (const auto& entry : profiles_) {
        if (!isSystemId(entry.id)) legacyIds.push_back(entry.id);
    }
    if (initialLegacyCount == 1 && legacyIds.size() == 1) {
        const ProfileEntry* target = nullptr;
        for (const auto& account : accounts) {
            if (account.id == preferredAccountId) {
                target = &account;
                break;
            }
        }
        if (!target && accounts.size() == 1) target = &accounts.front();
        if (target && !hasEntry(target->id) && moveLegacy(legacyIds.front(), *target)) ++moved;
    }
    if (moved > 0) {
        currentProfileId_.clear();
        profileLoaded_ = false;
        if (!saveProfilesIndexLocked())
            addNoticeLocked("旧版本地档案迁移失败");
        else
            addNoticeLocked("已将旧版本地档案迁移到对应 Switch 账户");
    }
    return moved;
}

std::string LocalStore::toJsonString() const {
    std::lock_guard<std::mutex> lk(mu_);
    json all = json::parse(settingsJsonStringLocked());
    json profile = json::parse(profileJsonStringLocked());
    for (auto& [key, value] : profile.items()) all[key] = std::move(value);
    return all.dump(2);
}

bool LocalStore::loadFromJsonString(const std::string& text) {
    std::lock_guard<std::mutex> lk(mu_);
    try {
        auto root = json::parse(text);
        favorites_.clear();
        favoriteStatus_.clear();
        favoriteUpdatedAt_.clear();
        favoriteRemovedAt_.clear();
        history_.clear();
        preferredRules_.clear();
        englishTitles_.clear();
        searchHistory_.clear();
        playerPrefs_ = PlayerPreferences{};
        searchPrefs_ = SearchPreferences{};
    coverCacheMb_ = 50;
    uiLanguage_ = "zh-Hans";
        bangumiToken_.clear();
        bangumiUsername_.clear();
        bangumiUserId_ = 0;
        if (root.contains("favorites") && root["favorites"].is_array()) {
            for (const auto& j : root["favorites"]) {
                auto it = itemFromJson(j);
                if (it.id > 0) favorites_.push_back(std::move(it));
            }
        }
        if (root.contains("favoriteStatus") && root["favoriteStatus"].is_object()) {
            for (auto it = root["favoriteStatus"].begin(); it != root["favoriteStatus"].end(); ++it) {
                try {
                    const int id = std::stoi(it.key());
                    const int status = it.value().get<int>();
                    if (status >= 1 && status <= 5) favoriteStatus_[id] = status;
                } catch (...) {}
            }
        }
        if (root.contains("favoriteUpdatedAt") && root["favoriteUpdatedAt"].is_object()) {
            for (auto it = root["favoriteUpdatedAt"].begin();
                 it != root["favoriteUpdatedAt"].end(); ++it) {
                try {
                    favoriteUpdatedAt_[std::stoi(it.key())] = it.value().get<long long>();
                } catch (...) {}
            }
        }
        if (root.contains("favoriteRemovedAt") && root["favoriteRemovedAt"].is_object()) {
            for (auto it = root["favoriteRemovedAt"].begin();
                 it != root["favoriteRemovedAt"].end(); ++it) {
                try { favoriteRemovedAt_[std::stoi(it.key())] = it.value().get<long long>(); }
                catch (...) {}
            }
        }
        if (root.contains("history") && root["history"].is_array()) {
            for (const auto& j : root["history"]) {
                if (!j.is_object() || !j.contains("item")) continue;
                HistoryEntry h;
                h.item = itemFromJson(j["item"]);
                if (h.item.id <= 0) continue;
                if (j.contains("episode") && j["episode"].is_number_integer()) h.episode = j["episode"].get<int>();
                if (j.contains("episodeTitle") && j["episodeTitle"].is_string()) h.episodeTitle = j["episodeTitle"].get<std::string>();
                if (j.contains("positionSec") && j["positionSec"].is_number()) h.positionSec = j["positionSec"].get<double>();
                history_.push_back(std::move(h));
            }
        }
        preferredRules_ = preferredRulesFromJson(root);
        if (root.contains("englishTitles") && root["englishTitles"].is_object()) {
            for (const auto& [key, value] : root["englishTitles"].items()) {
                if (!value.is_string() || value.get<std::string>().empty()) continue;
                try {
                    const int id = std::stoi(key);
                    if (id > 0) englishTitles_[id] = value.get<std::string>();
                } catch (...) {
                }
            }
        }
        if (root.contains("searchHistory") && root["searchHistory"].is_array()) {
            for (const auto& value : root["searchHistory"]) {
                if (value.is_string() && !value.get<std::string>().empty()) {
                    searchHistory_.push_back(value.get<std::string>());
                }
            }
        }
        playerPrefs_ = playerPrefsFromJson(root);
        searchPrefs_ = searchPrefsFromJson(root);
        if (root.contains("bangumiToken") && root["bangumiToken"].is_string())
            bangumiToken_ = root["bangumiToken"].get<std::string>();
        if (root.contains("bangumiUsername") && root["bangumiUsername"].is_string())
            bangumiUsername_ = root["bangumiUsername"].get<std::string>();
        if (root.contains("bangumiUserId") && root["bangumiUserId"].is_number_integer())
            bangumiUserId_ = root["bangumiUserId"].get<int>();
    if (root.contains("coverCacheMb") && root["coverCacheMb"].is_number_integer()) {
            const int mb = root["coverCacheMb"].get<int>();
            if (mb == 0 || mb == 20 || mb == 50 || mb == 100 || mb == 200)
        coverCacheMb_ = mb;
    }
    if (root.contains("uiLanguage") && root["uiLanguage"].is_string()) {
        const std::string code = root["uiLanguage"].get<std::string>();
        if (code == "zh-Hans" || code == "zh-Hant" || code == "en") uiLanguage_ = code;
    }
        loaded_ = true;
        return true;
    } catch (...) {
        return false;
    }
}

bool LocalStore::save() const {
    std::lock_guard<std::mutex> lk(mu_);
    return saveLocked();
}

bool LocalStore::isFavorite(int bgmId) const {
    std::lock_guard<std::mutex> lk(mu_);
    return std::any_of(favorites_.begin(), favorites_.end(),
                       [bgmId](const BangumiItem& it) { return it.id == bgmId; });
}

bool LocalStore::toggleFavorite(const BangumiItem& item) {
    if (item.id <= 0) return false;
    bool nowFav = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = std::find_if(favorites_.begin(), favorites_.end(),
                               [&item](const BangumiItem& x) { return x.id == item.id; });
        if (it != favorites_.end()) {
            favorites_.erase(it);
            favoriteStatus_.erase(item.id);
            favoriteUpdatedAt_.erase(item.id);
            favoriteRemovedAt_[item.id] = static_cast<long long>(std::time(nullptr));
            nowFav = false;
        } else {
            favorites_.insert(favorites_.begin(), item);
            favoriteStatus_[item.id] = 2;
            favoriteUpdatedAt_[item.id] = static_cast<long long>(std::time(nullptr));
            favoriteRemovedAt_.erase(item.id);
            nowFav = true;
        }
    }
    save();
    return nowFav;
}

std::vector<BangumiItem> LocalStore::favorites() const {
    std::lock_guard<std::mutex> lk(mu_);
    return favorites_;
}

int LocalStore::favoriteStatus(int bgmId) const {
    std::lock_guard<std::mutex> lk(mu_);
    const auto it = favoriteStatus_.find(bgmId);
    return it == favoriteStatus_.end() ? 2 : it->second;
}

long long LocalStore::favoriteUpdatedAt(int bgmId) const {
    std::lock_guard<std::mutex> lk(mu_);
    const auto it = favoriteUpdatedAt_.find(bgmId);
    return it == favoriteUpdatedAt_.end() ? 0 : it->second;
}

long long LocalStore::favoriteRemovedAt(int bgmId) const {
    std::lock_guard<std::mutex> lk(mu_);
    const auto it = favoriteRemovedAt_.find(bgmId);
    return it == favoriteRemovedAt_.end() ? 0 : it->second;
}

bool LocalStore::setFavoriteStatus(int bgmId, int status, long long updatedAt) {
    if (status < 1 || status > 5) return false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (std::none_of(favorites_.begin(), favorites_.end(),
                         [bgmId](const BangumiItem& it) { return it.id == bgmId; }))
            return false;
        favoriteStatus_[bgmId] = status;
        favoriteUpdatedAt_[bgmId] =
            updatedAt > 0 ? updatedAt : static_cast<long long>(std::time(nullptr));
    }
    save();
    return true;
}

bool LocalStore::removeFavorite(int bgmId) {
    if (bgmId <= 0) return false;
    bool removed = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        const auto oldSize = favorites_.size();
        favorites_.erase(std::remove_if(favorites_.begin(), favorites_.end(),
                                        [bgmId](const BangumiItem& item) {
                                            return item.id == bgmId;
                                        }),
                         favorites_.end());
        removed = favorites_.size() != oldSize;
        if (removed) {
            favoriteStatus_.erase(bgmId);
            favoriteUpdatedAt_.erase(bgmId);
            favoriteRemovedAt_[bgmId] = static_cast<long long>(std::time(nullptr));
        }
    }
    if (removed) save();
    return removed;
}

void LocalStore::recordHistory(const HistoryEntry& entry) {
    if (entry.item.id <= 0) return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        history_.erase(
            std::remove_if(history_.begin(), history_.end(),
                           [&entry](const HistoryEntry& h) { return h.item.id == entry.item.id; }),
            history_.end());
        history_.insert(history_.begin(), entry);
        if (history_.size() > kMaxHistory) history_.resize(kMaxHistory);
    }
    save();
}

std::vector<HistoryEntry> LocalStore::history() const {
    std::lock_guard<std::mutex> lk(mu_);
    return history_;
}

bool LocalStore::removeHistory(int bgmId) {
    if (bgmId <= 0) return false;
    bool removed = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        const auto oldSize = history_.size();
        history_.erase(std::remove_if(history_.begin(), history_.end(),
                                      [bgmId](const HistoryEntry& entry) {
                                          return entry.item.id == bgmId;
                                      }),
                       history_.end());
        removed = history_.size() != oldSize;
    }
    if (removed) save();
    return removed;
}

double LocalStore::resumePosition(int bgmId, int episode) const {
    std::lock_guard<std::mutex> lk(mu_);
    for (const auto& h : history_) {
        if (h.item.id == bgmId && h.episode == episode && h.positionSec > 1.0) {
            return h.positionSec;
        }
    }
    return 0.0;
}

void LocalStore::updateHistoryPosition(int bgmId, int episode, double positionSec) {
    if (bgmId <= 0 || episode <= 0) return;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (auto& h : history_) {
            if (h.item.id != bgmId || h.episode != episode) continue;
            if (positionSec < 0.0) positionSec = 0.0;
            if (std::fabs(h.positionSec - positionSec) > 0.25) {
                h.positionSec = positionSec;
                changed = true;
            }
            break;
        }
    }
    if (changed) save();
}

std::string LocalStore::preferredRule(int bgmId) const {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = preferredRules_.find(bgmId);
    return it == preferredRules_.end() ? std::string{} : it->second;
}

void LocalStore::setPreferredRule(int bgmId, const std::string& ruleName) {
    if (bgmId <= 0) return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (ruleName.empty()) {
            preferredRules_.erase(bgmId);
        } else {
            preferredRules_[bgmId] = ruleName;
        }
    }
    save();
}

std::vector<std::string> LocalStore::searchHistory() const {
    std::lock_guard<std::mutex> lk(mu_);
    return searchHistory_;
}

void LocalStore::addSearchHistory(const std::string& keyword) {
    if (keyword.empty()) return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        searchHistory_.erase(
            std::remove(searchHistory_.begin(), searchHistory_.end(), keyword),
            searchHistory_.end());
        searchHistory_.insert(searchHistory_.begin(), keyword);
        constexpr size_t kMaxSearchHistory = 10;
        if (searchHistory_.size() > kMaxSearchHistory) {
            searchHistory_.resize(kMaxSearchHistory);
        }
    }
    save();
}

void LocalStore::clearSearchHistory() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (searchHistory_.empty()) return;
        searchHistory_.clear();
    }
    save();
}

void LocalStore::removeSearchHistory(const std::string& keyword) {
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        const auto it = std::find(searchHistory_.begin(), searchHistory_.end(), keyword);
        if (it != searchHistory_.end()) {
            searchHistory_.erase(it);
            changed = true;
        }
    }
    if (changed) save();
}

PlayerPreferences LocalStore::playerPreferences() const {
    std::lock_guard<std::mutex> lk(mu_);
    return playerPrefs_;
}

void LocalStore::savePlayerPreferences(const PlayerPreferences& preferences) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        playerPrefs_ = preferences;
        playerPrefs_.volume = std::clamp(playerPrefs_.volume, 0.0, 100.0);
        playerPrefs_.danmakuOpacity =
            std::clamp(playerPrefs_.danmakuOpacity, 0.1, 1.0);
        if (playerPrefs_.danmakuSpeed <= 0.0) playerPrefs_.danmakuSpeed = 1.0;
        playerPrefs_.danmakuFontScale =
            std::clamp(playerPrefs_.danmakuFontScale, 0.5, 1.75);
        playerPrefs_.danmakuArea = std::clamp(playerPrefs_.danmakuArea, 0.25, 1.0);
        playerPrefs_.brightness = std::clamp(playerPrefs_.brightness, 0.2, 1.0);
        playerPrefs_.danmakuSourceMode = std::clamp(playerPrefs_.danmakuSourceMode, 0, 2);
        playerPrefs_.skipOutroSec = std::clamp(playerPrefs_.skipOutroSec, 0.0, 600.0);
    }
    save();
}

SearchPreferences LocalStore::searchPreferences() const {
    std::lock_guard<std::mutex> lk(mu_);
    return searchPrefs_;
}

void LocalStore::saveSearchPreferences(const SearchPreferences& preferences) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        searchPrefs_ = preferences;
        if (searchPrefs_.sort != "match" && searchPrefs_.sort != "heat" &&
            searchPrefs_.sort != "rank" && searchPrefs_.sort != "score") {
            searchPrefs_.sort = "match";
        }
        searchPrefs_.minScore = std::clamp(searchPrefs_.minScore, 0.0, 10.0);
        searchPrefs_.maxScore = std::clamp(searchPrefs_.maxScore, 0.0, 10.0);
        if (searchPrefs_.minScore > 0.0 && searchPrefs_.maxScore > 0.0 &&
            searchPrefs_.minScore > searchPrefs_.maxScore) {
            std::swap(searchPrefs_.minScore, searchPrefs_.maxScore);
        }
        if (searchPrefs_.tag.size() > 64) searchPrefs_.tag.clear();
        if (searchPrefs_.tag2.size() > 64) searchPrefs_.tag2.clear();
        if (searchPrefs_.year < 0) searchPrefs_.year = 0;
        if (searchPrefs_.yearFrom < 0) searchPrefs_.yearFrom = 0;
        if (searchPrefs_.yearTo < 0) searchPrefs_.yearTo = 0;
        if (searchPrefs_.yearFrom > 0 && searchPrefs_.yearTo > 0 &&
            searchPrefs_.yearFrom > searchPrefs_.yearTo) {
            std::swap(searchPrefs_.yearFrom, searchPrefs_.yearTo);
        }
        if (searchPrefs_.yearFrom == 0 && searchPrefs_.yearTo == 0 &&
            searchPrefs_.year > 0) {
            searchPrefs_.yearFrom = searchPrefs_.yearTo = searchPrefs_.year;
        }
        if (searchPrefs_.rankMax < 0) searchPrefs_.rankMax = 0;
        if (searchPrefs_.rankMin < 0) searchPrefs_.rankMin = 0;
        searchPrefs_.weekday = std::clamp(searchPrefs_.weekday, 0, 7);
        searchPrefs_.weekday2 = std::clamp(searchPrefs_.weekday2, 0, 7);
    }
    save();
}

int LocalStore::coverCacheSizeMb() const {
    std::lock_guard<std::mutex> lk(mu_);
    return coverCacheMb_;
}

void LocalStore::setCoverCacheSizeMb(int megabytes) {
    if (megabytes != 0 && megabytes != 20 && megabytes != 50 &&
        megabytes != 100 && megabytes != 200) return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        coverCacheMb_ = megabytes;
    }
    save();
}

std::string LocalStore::uiLanguageCode() const {
    std::lock_guard<std::mutex> lk(mu_);
    return uiLanguage_;
}

void LocalStore::setUiLanguageCode(const std::string& code) {
    if (code != "zh-Hans" && code != "zh-Hant" && code != "en") return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        uiLanguage_ = code;
    }
    save();
}

std::string LocalStore::englishTitle(int bgmId) const {
    std::lock_guard<std::mutex> lk(mu_);
    const auto it = englishTitles_.find(bgmId);
    return it == englishTitles_.end() ? std::string{} : it->second;
}

void LocalStore::setEnglishTitle(int bgmId, const std::string& title) {
    if (bgmId <= 0 || title.empty()) return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        const auto existing = englishTitles_.find(bgmId);
        if (existing != englishTitles_.end() && existing->second == title) return;
        englishTitles_[bgmId] = title;
    }
    save();
}

std::string LocalStore::bangumiAccessToken() const {
    std::lock_guard<std::mutex> lk(mu_);
    return bangumiToken_;
}

std::string LocalStore::bangumiUsername() const {
    std::lock_guard<std::mutex> lk(mu_);
    return bangumiUsername_;
}

int LocalStore::bangumiUserId() const {
    std::lock_guard<std::mutex> lk(mu_);
    return bangumiUserId_;
}

void LocalStore::saveBangumiAuth(const std::string& accessToken,
                                 const std::string& username, int userId) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        bangumiToken_ = accessToken;
        bangumiUsername_ = username;
        bangumiUserId_ = userId;
    }
    save();
}

void LocalStore::clearBangumiAuth() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        bangumiToken_.clear();
        bangumiUsername_.clear();
        bangumiUserId_ = 0;
    }
    save();
}

bool LocalStore::applySettingsJsonLocked(const std::string& text) {
    try {
        const json root = json::parse(text);
        if (!hasValidSettingsFields(root)) return false;
    } catch (...) {
        return false;
    }
    LocalStore temp("");
    if (!temp.loadFromJsonString(text)) return false;
    playerPrefs_ = temp.playerPrefs_;
    searchPrefs_ = temp.searchPrefs_;
    coverCacheMb_ = temp.coverCacheMb_;
    uiLanguage_ = temp.uiLanguage_;
    englishTitles_ = temp.englishTitles_;
    return true;
}

bool LocalStore::applyProfileJsonLocked(const std::string& text) {
    try {
        const json root = json::parse(text);
        if (!hasValidProfileFields(root)) return false;
    } catch (...) {
        return false;
    }
    LocalStore temp("");
    if (!temp.loadFromJsonString(text)) return false;
    resetProfileLocked();
    favorites_ = temp.favorites_;
    favoriteStatus_ = temp.favoriteStatus_;
    favoriteUpdatedAt_ = temp.favoriteUpdatedAt_;
    favoriteRemovedAt_ = temp.favoriteRemovedAt_;
    history_ = temp.history_;
    preferredRules_ = temp.preferredRules_;
    searchHistory_ = temp.searchHistory_;
    bangumiToken_ = temp.bangumiToken_;
    bangumiUsername_ = temp.bangumiUsername_;
    bangumiUserId_ = temp.bangumiUserId_;
    return true;
}

std::string LocalStore::settingsJsonStringLocked() const {
    json prefs = json{
        {"volume", playerPrefs_.volume},
        {"muted", playerPrefs_.muted},
        {"danmakuOpacity", playerPrefs_.danmakuOpacity},
        {"danmakuSpeed", playerPrefs_.danmakuSpeed},
        {"danmakuFontScale", playerPrefs_.danmakuFontScale},
        {"danmakuArea", playerPrefs_.danmakuArea},
        {"brightness", playerPrefs_.brightness},
        {"danmakuSourceMode", playerPrefs_.danmakuSourceMode},
        {"skipOutroSec", playerPrefs_.skipOutroSec},
    };
    json searchPrefs = json{
        {"sort", searchPrefs_.sort},
        {"tag", searchPrefs_.tag},
        {"tag2", searchPrefs_.tag2},
        {"minScore", searchPrefs_.minScore},
        {"maxScore", searchPrefs_.maxScore},
        {"year", searchPrefs_.year},
        {"yearFrom", searchPrefs_.yearFrom},
        {"yearTo", searchPrefs_.yearTo},
        {"rankMax", searchPrefs_.rankMax},
        {"rankMin", searchPrefs_.rankMin},
        {"weekday", searchPrefs_.weekday},
        {"weekday2", searchPrefs_.weekday2},
    };
    json englishTitles = json::object();
    for (const auto& [id, title] : englishTitles_) {
        englishTitles[std::to_string(id)] = title;
    }
    return json{{"playerPrefs", prefs},
                {"searchPrefs", searchPrefs},
                {"coverCacheMb", coverCacheMb_},
                {"uiLanguage", uiLanguage_},
                {"englishTitles", englishTitles}}
        .dump(2);
}

std::string LocalStore::profileJsonStringLocked() const {
    json favs = json::array();
    for (const auto& it : favorites_) favs.push_back(itemToJson(it));
    json favStatus = json::object();
    for (const auto& [id, status] : favoriteStatus_) favStatus[std::to_string(id)] = status;
    json favUpdated = json::object();
    for (const auto& [id, ts] : favoriteUpdatedAt_) favUpdated[std::to_string(id)] = ts;
    json favRemoved = json::object();
    for (const auto& [id, ts] : favoriteRemovedAt_) favRemoved[std::to_string(id)] = ts;
    json hist = json::array();
    for (const auto& h : history_) {
        hist.push_back(json{
            {"item", itemToJson(h.item)},
            {"episode", h.episode},
            {"episodeTitle", h.episodeTitle},
            {"positionSec", h.positionSec},
        });
    }
    json preferred = json::object();
    for (const auto& [id, ruleName] : preferredRules_) {
        preferred[std::to_string(id)] = ruleName;
    }
    json searches = json::array();
    for (const auto& word : searchHistory_) searches.push_back(word);
    return json{{"bangumiToken", bangumiToken_},
                {"bangumiUsername", bangumiUsername_},
                {"bangumiUserId", bangumiUserId_},
                {"favorites", favs},
                {"favoriteStatus", favStatus},
                {"favoriteUpdatedAt", favUpdated},
                {"favoriteRemovedAt", favRemoved},
                {"history", hist},
                {"preferredRules", preferred},
                {"searchHistory", searches}}
        .dump(2);
}

std::string LocalStore::settingsJsonString() const {
    std::lock_guard<std::mutex> lk(mu_);
    return settingsJsonStringLocked();
}

std::string LocalStore::profileJsonString() const {
    std::lock_guard<std::mutex> lk(mu_);
    return profileJsonStringLocked();
}

bool LocalStore::saveLocked() const {
    const std::string base = storageBaseDir(filePath_);
    if (base.empty()) return false;
    if (!writeTextFileAtomic(settingsPathFor(filePath_), settingsJsonStringLocked())) {
        return false;
    }
    if (profileLoaded_ && !currentProfileId_.empty()) {
        const std::string path = profileStorePathFor(filePath_, currentProfileId_);
        if (path.empty() ||
            !writeTextFileAtomic(path, profileJsonStringLocked())) {
            return false;
        }
    }
    return true;
}

bool LocalStore::writeProfileFileLocked(const std::string& profileId,
                                        const std::string& text,
                                        std::string* error) const {
    const std::string path = profileStorePathFor(filePath_, profileId);
    if (path.empty()) {
        if (error) *error = "invalid profile id";
        return false;
    }
    return writeTextFileAtomic(path, text, error);
}

std::string LocalStore::generateProfileIdLocked() const {
    const long long now = static_cast<long long>(std::time(nullptr));
    for (int i = 0; i < 1000; ++i) {
        const std::string id =
            "p" + std::to_string(now) + "-" + std::to_string(i);
        const bool used = std::any_of(profiles_.begin(), profiles_.end(),
                                      [&id](const ProfileEntry& entry) {
                                          return entry.id == id;
                                      });
        if (!used && !fileExists(profileDirFor(filePath_, id))) return id;
    }
    return {};
}

bool LocalStore::createFreshLayoutLocked() {
    const std::string id = "default";
    if (!writeTextFileAtomic(profileStorePathFor(filePath_, id),
                             LocalStore("").profileJsonString())) {
        return false;
    }
    if (!writeTextFileAtomic(settingsPathFor(filePath_), settingsJsonStringLocked())) {
        return false;
    }
    profiles_ = {ProfileEntry{id, defaultProfileName(1)}};
    lastUsedProfileId_ = id;
    return saveProfilesIndexLocked();
}

bool LocalStore::migrateLegacyLocked() {
    std::string legacyText;
    const bool readable = readTextFile(filePath_, &legacyText);
    backupFile(filePath_);

    LocalStore legacy("");
    const bool parsed = readable && legacy.loadFromJsonString(legacyText);
    const std::string id = "default";
    const std::string profileText =
        parsed ? legacy.profileJsonString() : LocalStore("").profileJsonString();
    const std::string settingsText =
        parsed ? legacy.settingsJsonString() : LocalStore("").settingsJsonString();
    if (!writeTextFileAtomic(profileStorePathFor(filePath_, id), profileText)) {
        addNoticeLocked("档案存储初始化失败，请检查 SD 卡");
        return false;
    }
    if (!writeTextFileAtomic(settingsPathFor(filePath_), settingsText)) {
        addNoticeLocked("档案存储初始化失败，请检查 SD 卡");
        return false;
    }
    profiles_ = {ProfileEntry{id, defaultProfileName(1)}};
    lastUsedProfileId_ = id;
    if (!saveProfilesIndexLocked()) {
        addNoticeLocked("档案索引写入失败，请检查 SD 卡");
        return false;
    }
    if (!parsed) {
        addNoticeLocked("旧 store.json 读取失败，已保留原文件备份并创建默认档案");
    }
    return true;
}

bool LocalStore::ensureStorageLayoutLocked() {
    const std::string indexPath = profilesIndexPathFor(filePath_);
    const bool hasIndex = fileExists(indexPath);
    if (!hasIndex) {
        // profiles.json is the commit marker for a new layout: it is written
        // last, after both settings.json and the profile store are durable.
        // If it is missing while the legacy store still exists, a previous
        // migration was interrupted (or an index was manually removed), so
        // re-run the lossless split from the authoritative legacy file. This
        // avoids treating a half-written new layout as committed and losing
        // the legacy global settings.
        if (fileExists(filePath_)) return migrateLegacyLocked();
        const bool hasSettings = fileExists(settingsPathFor(filePath_));
        const bool hasProfileStores = !scanProfileEntries(filePath_).empty();
        if (!hasSettings && !hasProfileStores) return createFreshLayoutLocked();
        return recoverProfilesIndexLocked(false);
    }
    return true;
}

bool LocalStore::loadProfilesIndexLocked() {
    std::string text;
    if (!readTextFile(profilesIndexPathFor(filePath_), &text)) return false;
    try {
        const json root = json::parse(text);
        if (!root.is_object() || !root.contains("profiles") ||
            !root["profiles"].is_array() || root["profiles"].empty()) {
            return false;
        }
        std::vector<ProfileEntry> entries;
        for (const auto& item : root["profiles"]) {
            if (!item.is_object()) continue;
            if (!item.contains("id") || !item["id"].is_string()) continue;
            const std::string id = item["id"].get<std::string>();
            if (!isValidProfileId(id)) continue;
            if (std::any_of(entries.begin(), entries.end(),
                            [&id](const ProfileEntry& entry) { return entry.id == id; })) {
                continue;
            }
            std::string name;
            if (item.contains("name") && item["name"].is_string()) {
                name = sanitizeProfileName(item["name"].get<std::string>());
            }
            if (name.empty()) name = defaultProfileName(entries.size() + 1);
            entries.push_back(ProfileEntry{id, name});
        }
        if (entries.empty()) return false;
        std::string lastUsed;
        if (root.contains("lastUsed") && root["lastUsed"].is_string()) {
            const std::string candidate = root["lastUsed"].get<std::string>();
            if (std::any_of(entries.begin(), entries.end(),
                            [&candidate](const ProfileEntry& entry) {
                                return entry.id == candidate;
                            })) {
                lastUsed = candidate;
            }
        }
        profiles_ = std::move(entries);
        lastUsedProfileId_ = std::move(lastUsed);
        return true;
    } catch (...) {
        return false;
    }
}

bool LocalStore::saveProfilesIndexLocked() {
    const std::string base = storageBaseDir(filePath_);
    if (base.empty()) return true;
    json entries = json::array();
    for (const auto& entry : profiles_) {
        entries.push_back(json{{"id", entry.id}, {"name", entry.name}});
    }
    const json root{{"version", 1},
                    {"lastUsed", lastUsedProfileId_},
                    {"profiles", entries}};
    return writeTextFileAtomic(profilesIndexPathFor(filePath_), root.dump(2));
}

bool LocalStore::recoverProfilesIndexLocked(bool indexWasCorrupt) {
    std::vector<ProfileEntry> entries = scanProfileEntries(filePath_);
    if (entries.empty()) {
        const std::string id = "default";
        if (!writeTextFileAtomic(profileStorePathFor(filePath_, id),
                                 LocalStore("").profileJsonString())) {
            return false;
        }
        entries.push_back(ProfileEntry{id, defaultProfileName(1)});
    }
    profiles_ = std::move(entries);
    lastUsedProfileId_ = profiles_.front().id;
    if (!saveProfilesIndexLocked()) return false;
    if (indexWasCorrupt) addNoticeLocked("档案索引损坏，已保留备份并重建档案列表");
    return true;
}

std::vector<ProfileEntry> LocalStore::profiles() const {
    std::lock_guard<std::mutex> lk(mu_);
    return profiles_;
}

std::vector<ProfileSummary> LocalStore::profileSummaries() const {
    std::vector<ProfileEntry> entries;
    std::string lastUsed;
    {
        std::lock_guard<std::mutex> lk(mu_);
        entries = profiles_;
        lastUsed = lastUsedProfileId_;
    }
    std::vector<ProfileSummary> summaries;
    summaries.reserve(entries.size());
    for (const auto& entry : entries) {
        ProfileSummary summary;
        summary.profile = entry;
        summary.lastUsed = entry.id == lastUsed;
        if (storageBaseDir(filePath_).empty()) {
            summaries.push_back(std::move(summary));
            continue;
        }
        std::string text;
        const std::string path = profileStorePathFor(filePath_, entry.id);
        if (!readTextFile(path, &text)) {
            summary.dataOk = false;
            summaries.push_back(std::move(summary));
            continue;
        }
        try {
            const json root = json::parse(text);
            if (!hasValidProfileFields(root)) {
                summary.dataOk = false;
            } else {
                if (root.contains("bangumiToken") && root["bangumiToken"].is_string()) {
                    summary.signedIn = !root["bangumiToken"].get<std::string>().empty();
                }
                if (root.contains("bangumiUsername") &&
                    root["bangumiUsername"].is_string()) {
                    summary.bangumiUsername = root["bangumiUsername"].get<std::string>();
                }
                if (root.contains("bangumiUserId") &&
                    root["bangumiUserId"].is_number_integer()) {
                    summary.bangumiUserId = root["bangumiUserId"].get<int>();
                }
            }
        } catch (...) {
            summary.dataOk = false;
        }
        summaries.push_back(std::move(summary));
    }
    return summaries;
}

std::string LocalStore::suggestProfileName() const {
    std::vector<ProfileEntry> entries;
    {
        std::lock_guard<std::mutex> lk(mu_);
        entries = profiles_;
    }
    for (int n = 1; n < 10000; ++n) {
        const std::string candidate = defaultProfileName(static_cast<size_t>(n));
        if (std::none_of(entries.begin(), entries.end(),
                         [&candidate](const ProfileEntry& entry) {
                             return entry.name == candidate;
                         })) {
            return candidate;
        }
    }
    return defaultProfileName(entries.size() + 1);
}

std::string LocalStore::lastUsedProfileId() const {
    std::lock_guard<std::mutex> lk(mu_);
    return lastUsedProfileId_;
}

std::string LocalStore::currentProfileId() const {
    std::lock_guard<std::mutex> lk(mu_);
    return currentProfileId_;
}

bool LocalStore::setLastUsedProfile(const std::string& profileId) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!isValidProfileId(profileId)) return false;
    if (std::none_of(profiles_.begin(), profiles_.end(),
                     [&profileId](const ProfileEntry& entry) {
                         return entry.id == profileId;
                     })) {
        return false;
    }
    lastUsedProfileId_ = profileId;
    return saveProfilesIndexLocked();
}

bool LocalStore::createProfile(const std::string& displayName, std::string* createdId,
                               std::string* error) {
    std::lock_guard<std::mutex> lk(mu_);
    if (error) error->clear();
    const std::string clean = sanitizeProfileName(displayName);
    if (clean.empty()) {
        if (error) *error = "profile name is empty";
        return false;
    }
    const std::string id = generateProfileIdLocked();
    if (id.empty()) {
        if (error) *error = "could not generate a profile id";
        return false;
    }
    if (!writeProfileFileLocked(id, LocalStore("").profileJsonString(), error)) return false;
    profiles_.push_back(ProfileEntry{id, clean});
    if (!saveProfilesIndexLocked()) {
        profiles_.pop_back();
        std::error_code ignored;
        fs::remove_all(profileDirFor(filePath_, id), ignored);
        if (error) *error = "could not save profile index";
        return false;
    }
    if (createdId) *createdId = id;
    return true;
}

bool LocalStore::renameProfile(const std::string& profileId, const std::string& displayName,
                               std::string* error) {
    std::lock_guard<std::mutex> lk(mu_);
    if (error) error->clear();
    if (!isValidProfileId(profileId)) {
        if (error) *error = "invalid profile id";
        return false;
    }
    const std::string clean = sanitizeProfileName(displayName);
    if (clean.empty()) {
        if (error) *error = "profile name is empty";
        return false;
    }
    auto entry = std::find_if(profiles_.begin(), profiles_.end(),
                              [&profileId](const ProfileEntry& item) {
                                  return item.id == profileId;
                              });
    if (entry == profiles_.end()) {
        if (error) *error = "profile not found";
        return false;
    }
    const std::string oldName = entry->name;
    entry->name = clean;
    if (!saveProfilesIndexLocked()) {
        entry->name = oldName;
        if (error) *error = "could not save profile index";
        return false;
    }
    return true;
}

bool LocalStore::canDeleteProfile(const std::string& profileId) const {
    std::lock_guard<std::mutex> lk(mu_);
    if (profiles_.size() <= 1 || !isValidProfileId(profileId)) return false;
    return std::any_of(profiles_.begin(), profiles_.end(),
                       [&profileId](const ProfileEntry& entry) {
                           return entry.id == profileId;
                       });
}

bool LocalStore::deleteProfile(const std::string& profileId, std::string* error) {
    std::lock_guard<std::mutex> lk(mu_);
    if (error) error->clear();
    if (!isValidProfileId(profileId)) {
        if (error) *error = "invalid profile id";
        return false;
    }
    if (profiles_.size() <= 1) {
        if (error) *error = "at least one profile must remain";
        return false;
    }
    auto entry = std::find_if(profiles_.begin(), profiles_.end(),
                              [&profileId](const ProfileEntry& item) {
                                  return item.id == profileId;
                              });
    if (entry == profiles_.end()) {
        if (error) *error = "profile not found";
        return false;
    }
    const std::string profileDir = profileDirFor(filePath_, profileId);
    if (!profileDir.empty()) {
        std::error_code ec;
        fs::remove_all(profileDir, ec);
        if (ec) {
            if (error) *error = "could not remove profile directory";
            return false;
        }
    }
    const bool wasCurrent = currentProfileId_ == profileId;
    const bool wasLastUsed = lastUsedProfileId_ == profileId;
    profiles_.erase(entry);
    if (wasCurrent) {
        currentProfileId_.clear();
        profileLoaded_ = false;
        resetProfileLocked();
    }
    if (wasLastUsed) lastUsedProfileId_ = profiles_.front().id;
    if (!saveProfilesIndexLocked()) {
        if (error) *error = "could not save profile index";
        return false;
    }
    return true;
}

std::vector<std::string> LocalStore::startupNotices() const {
    std::lock_guard<std::mutex> lk(mu_);
    return startupNotices_;
}

void LocalStore::clearStartupNotices() {
    std::lock_guard<std::mutex> lk(mu_);
    startupNotices_.clear();
}

}  // namespace kazumi
