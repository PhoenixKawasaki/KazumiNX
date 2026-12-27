#include "core/store.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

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
        p.danmakuOpacity = std::clamp(j["danmakuOpacity"].get<double>(), 0.0, 1.0);
    }
    if (j.contains("danmakuSpeed") && j["danmakuSpeed"].is_number()) {
        const double v = j["danmakuSpeed"].get<double>();
        if (v > 0.0) p.danmakuSpeed = v;
    }
    if (j.contains("danmakuFontScale") && j["danmakuFontScale"].is_number()) {
        const double v = j["danmakuFontScale"].get<double>();
        if (v > 0.0) p.danmakuFontScale = v;
    }
    if (j.contains("danmakuArea") && j["danmakuArea"].is_number()) {
        p.danmakuArea = std::clamp(j["danmakuArea"].get<double>(), 0.3, 1.0);
    }
    if (j.contains("brightness") && j["brightness"].is_number()) {
        p.brightness = std::clamp(j["brightness"].get<double>(), 0.2, 1.0);
    }
    if (j.contains("danmakuSourceMode") && j["danmakuSourceMode"].is_number_integer()) {
        p.danmakuSourceMode = std::clamp(j["danmakuSourceMode"].get<int>(), 0, 2);
    }
    if (j.contains("skipIntroSec") && j["skipIntroSec"].is_number()) {
        p.skipIntroSec = std::clamp(j["skipIntroSec"].get<double>(), 0.0, 600.0);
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

}  // namespace

LocalStore& LocalStore::instance() {
    static LocalStore s;
    return s;
}

LocalStore::LocalStore(std::string filePath) : filePath_(std::move(filePath)) {}

void LocalStore::load() {
    std::lock_guard<std::mutex> lk(mu_);
    loaded_ = true;
    std::ifstream f(filePath_);
    if (!f.is_open()) return;
    std::ostringstream ss;
    ss << f.rdbuf();
    const std::string text = ss.str();
    if (text.empty()) return;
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
    } catch (...) {
    }
}

std::string LocalStore::toJsonString() const {
    std::lock_guard<std::mutex> lk(mu_);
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
    json englishTitles = json::object();
    for (const auto& [id, title] : englishTitles_) {
        englishTitles[std::to_string(id)] = title;
    }
    json searches = json::array();
    for (const auto& word : searchHistory_) searches.push_back(word);
    json prefs = json{
        {"volume", playerPrefs_.volume},
        {"muted", playerPrefs_.muted},
        {"danmakuOpacity", playerPrefs_.danmakuOpacity},
        {"danmakuSpeed", playerPrefs_.danmakuSpeed},
        {"danmakuFontScale", playerPrefs_.danmakuFontScale},
        {"danmakuArea", playerPrefs_.danmakuArea},
        {"brightness", playerPrefs_.brightness},
        {"danmakuSourceMode", playerPrefs_.danmakuSourceMode},
        {"skipIntroSec", playerPrefs_.skipIntroSec},
        {"skipOutroSec", playerPrefs_.skipOutroSec},
    };
    json searchPrefs = json{
        {"sort", searchPrefs_.sort},
        {"tag", searchPrefs_.tag},
        {"tag2", searchPrefs_.tag2},
        {"minScore", searchPrefs_.minScore},
        {"year", searchPrefs_.year},
        {"rankMax", searchPrefs_.rankMax},
        {"rankMin", searchPrefs_.rankMin},
        {"weekday", searchPrefs_.weekday},
        {"weekday2", searchPrefs_.weekday2},
    };
    return json{{"favorites", favs}, {"favoriteStatus", favStatus},
                {"favoriteUpdatedAt", favUpdated}, {"favoriteRemovedAt", favRemoved},
                {"history", hist}, {"preferredRules", preferred},
                {"englishTitles", englishTitles},
                {"searchHistory", searches}, {"playerPrefs", prefs},
           {"searchPrefs", searchPrefs}, {"coverCacheMb", coverCacheMb_},
           {"uiLanguage", uiLanguage_},
                {"bangumiToken", bangumiToken_},
                {"bangumiUsername", bangumiUsername_}, {"bangumiUserId", bangumiUserId_}}.dump(2);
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
    const std::string payload = toJsonString();
    std::ofstream f(filePath_, std::ios::trunc);
    if (!f.is_open()) return false;
    f << payload;
    return f.good();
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
            std::clamp(playerPrefs_.danmakuOpacity, 0.0, 1.0);
        if (playerPrefs_.danmakuSpeed <= 0.0) playerPrefs_.danmakuSpeed = 1.0;
        if (playerPrefs_.danmakuFontScale <= 0.0) playerPrefs_.danmakuFontScale = 1.0;
        playerPrefs_.danmakuArea = std::clamp(playerPrefs_.danmakuArea, 0.3, 1.0);
        playerPrefs_.brightness = std::clamp(playerPrefs_.brightness, 0.2, 1.0);
        playerPrefs_.danmakuSourceMode = std::clamp(playerPrefs_.danmakuSourceMode, 0, 2);
        playerPrefs_.skipIntroSec = std::clamp(playerPrefs_.skipIntroSec, 0.0, 600.0);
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

}  // namespace kazumi
