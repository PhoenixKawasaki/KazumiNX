#include "core/animeko_danmaku_parse.hpp"

#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>

namespace kazumi {
namespace {

using nlohmann::json;

std::string scalarText(const json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_number_integer()) return std::to_string(value.get<long long>());
    if (value.is_number_unsigned()) return std::to_string(value.get<unsigned long long>());
    return {};
}

int positiveInt(const std::string& raw) {
    if (raw.empty()) return 0;
    long long value = 0;
    for (char c : raw) {
        if (c < '0' || c > '9') return 0;
        value = value * 10 + (c - '0');
        if (value > 100000) return 0;
    }
    return static_cast<int>(value);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

bool parseAnimekoSubjectEpisodesJson(const std::string& jsonText,
                                     std::vector<AnimekoEpisodeRef>& out,
                                     std::string* error) {
    out.clear();
    auto root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        if (error) *error = "Animeko subject response is not a JSON object";
        return false;
    }
    if (!root.contains("episodes") || !root["episodes"].is_array()) {
        if (error) *error = "Animeko subject response missing episodes[]";
        return false;
    }
    for (const auto& e : root["episodes"]) {
        if (!e.is_object()) continue;
        AnimekoEpisodeRef ref;
        if (e.contains("episodeId") && e["episodeId"].is_number_integer()) {
            ref.episodeId = e["episodeId"].get<long long>();
        } else if (e.contains("episodeId") && e["episodeId"].is_string()) {
            try {
                ref.episodeId = std::stoll(e["episodeId"].get<std::string>());
            } catch (...) {
                ref.episodeId = 0;
            }
        }
        if (ref.episodeId <= 0) continue;
        if (e.contains("sort")) ref.sort = scalarText(e["sort"]);
        if (e.contains("ep")) ref.ep = scalarText(e["ep"]);
        if (e.contains("type") && e["type"].is_string()) ref.type = e["type"].get<std::string>();
        if (e.contains("nameCn") && e["nameCn"].is_string() && !e["nameCn"].get<std::string>().empty()) {
            ref.title = e["nameCn"].get<std::string>();
        } else if (e.contains("name") && e["name"].is_string()) {
            ref.title = e["name"].get<std::string>();
        }
        out.push_back(std::move(ref));
    }
    if (out.empty()) {
        if (error) *error = "Animeko subject has no episodes";
        return false;
    }
    return true;
}

long long pickAnimekoMainEpisodeId(const std::vector<AnimekoEpisodeRef>& episodes,
                                   int episode, AnimekoEpisodeRef* picked) {
    if (episode <= 0) return 0;
    long long found = 0;
    for (const auto& ref : episodes) {
        if (ref.type != "MAIN") continue;
        if (positiveInt(ref.ep) != episode) continue;
        if (found != 0 && found != ref.episodeId) return 0;  // ambiguous
        found = ref.episodeId;
        if (picked) *picked = ref;
    }
    if (found != 0) return found;
    // Some titles only fill sort; apply the same exact numeric rule there.
    for (const auto& ref : episodes) {
        if (ref.type != "MAIN") continue;
        if (positiveInt(ref.sort) != episode) continue;
        if (found != 0 && found != ref.episodeId) return 0;
        found = ref.episodeId;
        if (picked) *picked = ref;
    }
    return found;
}

DanmakuResult parseAnimekoPoolJson(const std::string& jsonText) {
    DanmakuResult res;
    auto root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        res.error = "Animeko pool response is not a JSON object";
        return res;
    }
    const std::string status = root.value("status", std::string{});
    if (status != "READY") {
        res.error = "Animeko pool status=" + (status.empty() ? "unknown" : status);
        if (root.contains("retryAfterSeconds") && root["retryAfterSeconds"].is_number_integer()) {
            res.error += " retry=" + std::to_string(root["retryAfterSeconds"].get<int>());
        }
        return res;
    }
    if (!root.contains("items") || !root["items"].is_array()) {
        res.error = "Animeko pool READY but missing items[]";
        return res;
    }
    for (const auto& item : root["items"]) {
        if (!item.is_object()) continue;
        if (!item.contains("text") || !item["text"].is_string()) continue;
        const std::string text = item["text"].get<std::string>();
        if (text.empty()) continue;
        DanmakuEntry entry;
        entry.message = text;
        if (item.contains("playTime") && item["playTime"].is_number_integer()) {
            entry.time = static_cast<double>(item["playTime"].get<long long>()) / 1000.0;
        } else if (item.contains("playTime") && item["playTime"].is_number_unsigned()) {
            entry.time = static_cast<double>(item["playTime"].get<unsigned long long>()) / 1000.0;
        }
        if (entry.time < 0.0) continue;
        if (item.contains("color") && item["color"].is_number_integer()) {
            entry.colorRgb = static_cast<uint32_t>(item["color"].get<long long>()) & 0xFFFFFFu;
        }
        std::string location = "NORMAL";
        if (item.contains("location") && item["location"].is_string()) {
            location = item["location"].get<std::string>();
        }
        if (location == "TOP") entry.type = 5;
        else if (location == "BOTTOM") entry.type = 4;
        else entry.type = 1;
        if (item.contains("origin") && item["origin"].is_string()) {
            entry.source = lowerAscii(item["origin"].get<std::string>());
        } else {
            entry.source = "animeko";
        }
        res.entries.push_back(std::move(entry));
    }
    return res;
}

}  // namespace kazumi
