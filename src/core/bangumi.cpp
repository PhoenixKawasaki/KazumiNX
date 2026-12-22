#include "core/bangumi.hpp"

#include "core/image_accel.hpp"

#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <cctype>
#include <nlohmann/json.hpp>

namespace kazumi {
namespace {

using nlohmann::json;

std::string jsonStr(const json& obj, const char* key) {
    auto it = obj.find(key);
    if (it != obj.end() && it->is_string()) return it->get<std::string>();
    return {};
}

int jsonInt(const json& obj, const char* key, int fallback = 0) {
    auto it = obj.find(key);
    if (it != obj.end() && it->is_number_integer()) return it->get<int>();
    return fallback;
}

double jsonDouble(const json& obj, const char* key, double fallback = 0.0) {
    auto it = obj.find(key);
    if (it != obj.end() && it->is_number()) return it->get<double>();
    return fallback;
}

std::string trimText(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

void appendUtf8(std::string& out, unsigned long cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string decodeHtmlEntities(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] != '&') {
            out.push_back(in[i]);
            continue;
        }
        const size_t semi = in.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) {
            out.push_back(in[i]);
            continue;
        }
        const std::string entity = in.substr(i + 1, semi - i - 1);
        if (entity == "amp") out.push_back('&');
        else if (entity == "lt") out.push_back('<');
        else if (entity == "gt") out.push_back('>');
        else if (entity == "quot") out.push_back('"');
        else if (entity == "apos" || entity == "#39" || entity == "#x27") out.push_back('\'');
        else if (entity == "nbsp") out.push_back(' ');
        else if (!entity.empty() && entity[0] == '#') {
            try {
                const bool hexEntity =
                    entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
                const unsigned long cp =
                    std::stoul(entity.substr(hexEntity ? 2 : 1), nullptr,
                               hexEntity ? 16 : 10);
                appendUtf8(out, cp);
            } catch (...) {
                out += in.substr(i, semi - i + 1);
            }
        } else {
            out += in.substr(i, semi - i + 1);
        }
        i = semi;
    }
    return out;
}

std::string stripTags(const std::string& in) {
    std::string out;
    bool inTag = false;
    for (char c : in) {
        if (c == '<') {
            inTag = true;
        } else if (c == '>') {
            inTag = false;
        } else if (!inTag) {
            out.push_back(c);
        }
    }
    return trimText(decodeHtmlEntities(out));
}

std::string attrValue(const std::string& tag, const std::string& name) {
    const std::string needle = name + "=\"";
    const size_t pos = tag.find(needle);
    if (pos == std::string::npos) return {};
    const size_t start = pos + needle.size();
    const size_t end = tag.find('"', start);
    return end == std::string::npos ? std::string{} : tag.substr(start, end - start);
}

std::string encodeSearchKeyword(const std::string& text) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

BangumiItem parseSubject(const json& s, int weekdayHint = 0) {
    BangumiItem item;
    item.id = jsonInt(s, "id");
    item.name = jsonStr(s, "name");
    item.nameCn = jsonStr(s, "nameCN");
    if (item.nameCn.empty()) item.nameCn = jsonStr(s, "name_cn");
    item.summary = jsonStr(s, "summary");
    item.airDate = jsonStr(s, "date");
    if (item.airDate.empty()) item.airDate = jsonStr(s, "air_date");
    item.airWeekday = weekdayHint;

    if (auto it = s.find("rating"); it != s.end() && it->is_object()) {
        item.ratingScore = jsonDouble(*it, "score");
        item.rank = jsonInt(*it, "rank");
    }
    if (item.rank == 0) item.rank = jsonInt(s, "rank");

    if (auto it = s.find("images"); it != s.end() && it->is_object()) {
        item.coverUrl = jsonStr(*it, "common");
        if (item.coverUrl.empty()) item.coverUrl = jsonStr(*it, "large");
        if (item.coverUrl.empty()) item.coverUrl = jsonStr(*it, "medium");
    }
    return item;
}

template<class Result, size_t N>
Result fetchWithFallback(IHttpClient& http, const std::string (&urls)[N],
                         Result (*parse)(const std::string&)) {
    Result failure;
    for (const auto& url : urls) {
        HttpRequest req;
        req.url = url;
        req.headers = {{"Accept", "application/json"}};
        auto resp = http.send(req);
        std::string error;
        if (resp.ok()) {
            auto parsed = parse(resp.body);
            if (parsed.ok()) return parsed;
            error = parsed.error;
        } else {
            error = resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode) : resp.error;
        }
        const auto start = url.find("://") + 3;
        if (!failure.error.empty()) failure.error += " | ";
        failure.error += url.substr(start, url.find('/', start) - start) + ": " + error;
    }
    return failure;
}

std::string currentSeasonCalendarUrl() {
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
#if defined(_WIN32)
    gmtime_s(&tmBuf, &now);
#else
    gmtime_r(&now, &tmBuf);
#endif
    int year = tmBuf.tm_year + 1900;
    int month = tmBuf.tm_mon + 1;
    if (year < 2020 || year > 2100) {
        year = 2026;
        month = 10;
    }
    int startMonth = ((month - 1) / 3) * 3 + 1;
    int endMonth = startMonth + 2;
    int endDay = (endMonth == 3 || endMonth == 12) ? 31 : 30;
    char buf[128];
    std::snprintf(buf, sizeof(buf),
                  "https://api.kazumi.fyi/kazumi/v1/calendar/season?start=%04d-%02d-01&end=%04d-%02d-%02d",
                  year, startMonth, year, endMonth, endDay);
    return buf;
}

}  // namespace

BangumiApi::BangumiApi(IHttpClient& http) : http_(http) {}

CalendarResult BangumiApi::fetchCalendar() {
    const std::string urls[] = {
        currentSeasonCalendarUrl(),
        "https://next.bgm.tv/p1/calendar",
        "https://api.bgm.tv/calendar",
    };
    return fetchWithFallback(http_, urls, parseCalendarJson);
}

BangumiListResult BangumiApi::fetchTrending(int limit, const std::string& tag, int offset) {
    std::string mirror = "https://api.kazumi.fyi/kazumi/v1/popular/subjects?";
    if (!tag.empty()) mirror += "tag=" + encodeSearchKeyword(tag) + "&";
    mirror += "limit=" + std::to_string(limit);
    if (offset > 0) mirror += "&offset=" + std::to_string(offset);
    if (!tag.empty()) {
        const std::string urls[] = {mirror};
        return fetchWithFallback(http_, urls, parseTrendingJson);
    }
    const std::string urls[] = {
        mirror,
        "https://next.bgm.tv/p1/trending/subjects?type=2&limit=" + std::to_string(limit) +
            (offset > 0 ? "&offset=" + std::to_string(offset) : ""),
    };
    return fetchWithFallback(http_, urls, parseTrendingJson);
}

SubjectDetailResult BangumiApi::parseSubjectDetailJson(const std::string& jsonText) {
    SubjectDetailResult res;
    json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        res.error = "subject detail response is not a JSON object";
        return res;
    }
    if (root.contains("summary") && root["summary"].is_string()) {
        res.summary = root["summary"].get<std::string>();
    }
    if (root.contains("tags") && root["tags"].is_array()) {
        for (const auto& tag : root["tags"]) {
            if (!tag.is_object() || !tag.contains("name") || !tag["name"].is_string()) continue;
            const std::string name = tag["name"].get<std::string>();
            if (name.empty()) continue;
            SubjectTag out;
            out.name = name;
            if (tag.contains("count") && tag["count"].is_number_integer()) {
                out.count = tag["count"].get<int>();
            }
            res.tags.push_back(std::move(out));
        }
    }
    if (root.contains("infobox") && root["infobox"].is_array()) {
        for (const auto& field : root["infobox"]) {
            if (!field.is_object() || !field.contains("key") || !field["key"].is_string()) continue;
            SubjectInfoField out;
            out.key = field["key"].get<std::string>();
            if (out.key.empty()) continue;
            if (field.contains("value")) {
                const auto& value = field["value"];
                if (value.is_string()) {
                    const std::string text = value.get<std::string>();
                    if (!text.empty()) out.values.push_back(text);
                } else if (value.is_array()) {
                    for (const auto& part : value) {
                        if (part.is_string() && !part.get<std::string>().empty()) {
                            out.values.push_back(part.get<std::string>());
                        }
                    }
                }
            }
            if (!out.values.empty()) res.infobox.push_back(std::move(out));
        }
    }
    return res;
}

SubjectDetailResult BangumiApi::fetchSubjectDetail(int subjectId) {
    SubjectDetailResult failed;
    if (subjectId <= 0) {
        failed.error = "invalid subject id";
        return failed;
    }
    HttpRequest req;
    req.method = "GET";
    req.url = "https://api.bgm.tv/v0/subjects/" + std::to_string(subjectId);
    req.timeoutSec = 12;
    req.headers = {
        {"Accept", "application/json"},
    };
    const HttpResponse resp = http_.send(req);
    if (!resp.ok()) {
        failed.error = "subject detail: " +
                       (resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode) : resp.error);
        return failed;
    }
    auto parsed = parseSubjectDetailJson(resp.body);
    if (!parsed.ok()) {
        failed.error = "subject detail: " + parsed.error;
        return failed;
    }
    return parsed;
}

SubjectCharactersResult BangumiApi::parseSubjectCharactersJson(const std::string& jsonText) {
    SubjectCharactersResult res;
    json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded()) {
        res.error = "characters response is not valid JSON";
        return res;
    }
    if (root.is_object() && root.contains("data")) root = root["data"];
    if (!root.is_array()) {
        res.error = "characters response is not an array";
        return res;
    }
    for (const auto& item : root) {
        if (!item.is_object()) continue;
        SubjectCharacter character;
        if (item.contains("id") && item["id"].is_number_integer()) {
            character.id = item["id"].get<int>();
        }
        if (item.contains("name") && item["name"].is_string()) {
            character.name = item["name"].get<std::string>();
        }
        if (character.name.empty()) continue;
        if (item.contains("relation") && item["relation"].is_string()) {
            character.relation = item["relation"].get<std::string>();
        }
        if (item.contains("images") && item["images"].is_object()) {
            const auto& images = item["images"];
            for (const char* key : {"grid", "medium", "small", "large"}) {
                if (images.contains(key) && images[key].is_string()) {
                    const std::string url = images[key].get<std::string>();
                    if (!url.empty()) {
                        character.imageUrl = url;
                        break;
                    }
                }
            }
        }
        if (item.contains("actors") && item["actors"].is_array()) {
            for (const auto& actor : item["actors"]) {
                if (actor.is_object() && actor.contains("name") &&
                    actor["name"].is_string()) {
                    const std::string name = actor["name"].get<std::string>();
                    if (!name.empty()) character.actors.push_back(name);
                }
            }
        }
        res.items.push_back(std::move(character));
    }
    return res;
}

SubjectCharactersResult BangumiApi::fetchSubjectCharacters(int subjectId) {
    SubjectCharactersResult failed;
    if (subjectId <= 0) {
        failed.error = "invalid subject id";
        return failed;
    }
    HttpRequest req;
    req.method = "GET";
    req.url = "https://api.bgm.tv/v0/subjects/" + std::to_string(subjectId) + "/characters";
    req.timeoutSec = 12;
    req.headers = {
        {"Accept", "application/json"},
    };
    const HttpResponse resp = http_.send(req);
    if (!resp.ok()) {
        failed.error = "subject characters: " +
                       (resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode) : resp.error);
        return failed;
    }
    auto parsed = parseSubjectCharactersJson(resp.body);
    if (!parsed.ok()) {
        failed.error = "subject characters: " + parsed.error;
        return failed;
    }
    return parsed;
}

SubjectRelationsResult BangumiApi::parseSubjectRelationsJson(const std::string& jsonText) {
    SubjectRelationsResult res;
    json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded()) {
        res.error = "relations response is not valid JSON";
        return res;
    }
    if (root.is_object() && root.contains("data")) root = root["data"];
    if (!root.is_array()) {
        res.error = "relations response is not an array";
        return res;
    }
    std::vector<int> seen;
    for (const auto& entry : root) {
        if (!entry.is_object()) continue;
        const int type = entry.value("type", 0);
        if (type != 2) continue;  // anime only, same as upstream selectRelatedAnime
        SubjectRelation relation;
        relation.item.id = entry.value("id", 0);
        if (relation.item.id <= 0) continue;
        bool duplicate = false;
        for (int id : seen) {
            if (id == relation.item.id) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        relation.item.name = entry.value("name", std::string());
        relation.item.nameCn = entry.value("name_cn", std::string());
        if (relation.item.name.empty() && relation.item.nameCn.empty()) continue;
        relation.item.summary = entry.value("summary", std::string());
        relation.relation = entry.value("relation", std::string("关联"));
        if (relation.relation.empty()) relation.relation = "关联";
        if (entry.contains("images") && entry["images"].is_object()) {
            const auto& images = entry["images"];
            for (const char* key : {"large", "common", "medium", "small", "grid"}) {
                if (images.contains(key) && images[key].is_string()) {
                    const std::string url = images[key].get<std::string>();
                    if (!url.empty()) {
                        relation.item.coverUrl = url;
                        break;
                    }
                }
            }
        }
        seen.push_back(relation.item.id);
        res.items.push_back(std::move(relation));
    }
    return res;
}

SubjectRelationsResult BangumiApi::fetchSubjectRelations(int subjectId) {
    SubjectRelationsResult failed;
    if (subjectId <= 0) {
        failed.error = "invalid subject id";
        return failed;
    }
    HttpRequest req;
    req.method = "GET";
    req.url = "https://api.bgm.tv/v0/subjects/" + std::to_string(subjectId) + "/subjects";
    req.timeoutSec = 12;
    req.headers = {
        {"Accept", "application/json"},
    };
    const HttpResponse resp = http_.send(req);
    if (!resp.ok()) {
        failed.error = "subject relations: " +
                       (resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode) : resp.error);
        return failed;
    }
    auto parsed = parseSubjectRelationsJson(resp.body);
    if (!parsed.ok()) {
        failed.error = "subject relations: " + parsed.error;
        return failed;
    }
    return parsed;
}

BangumiMeResult BangumiApi::parseMeJson(const std::string& jsonText) {
    BangumiMeResult result;
    try {
        const auto root = json::parse(jsonText);
        if (!root.is_object()) {
            result.error = "me response is not an object";
            return result;
        }
        result.user.id = jsonInt(root, "id");
        result.user.username = jsonStr(root, "username");
        result.user.nickname = jsonStr(root, "nickname");
        if (result.user.id <= 0 || result.user.username.empty()) {
            result.error = "me response missing id or username";
            return result;
        }
    } catch (...) {
        result.error = "invalid me JSON";
    }
    return result;
}

SubjectCommentsResult BangumiApi::parseSubjectCommentsJson(const std::string& jsonText) {
    SubjectCommentsResult res;
    json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        res.error = "comments response is not valid JSON";
        return res;
    }
    if (root.contains("total") && root["total"].is_number_integer()) {
        res.total = root["total"].get<int>();
    }
    const json* list = nullptr;
    if (root.contains("list") && root["list"].is_array()) list = &root["list"];
    else if (root.contains("data") && root["data"].is_array()) list = &root["data"];
    if (!list) {
        res.error = "comments response has no list";
        return res;
    }
    for (const auto& item : *list) {
        if (!item.is_object()) continue;
        SubjectComment comment;
        if (item.contains("id") && item["id"].is_number_integer()) {
            comment.id = item["id"].get<int>();
        }
        if (item.contains("user") && item["user"].is_object()) {
            const auto& user = item["user"];
            if (user.contains("nickname") && user["nickname"].is_string()) {
                comment.user = user["nickname"].get<std::string>();
            } else if (user.contains("username") && user["username"].is_string()) {
                comment.user = user["username"].get<std::string>();
            }
        }
        if (item.contains("comment") && item["comment"].is_string()) {
            comment.content = item["comment"].get<std::string>();
        } else if (item.contains("content") && item["content"].is_string()) {
            comment.content = item["content"].get<std::string>();
        }
        if (item.contains("rate") && item["rate"].is_number_integer()) {
            comment.rate = item["rate"].get<int>();
        }
        if (comment.content.empty()) continue;
        res.items.push_back(std::move(comment));
    }
    return res;
}

SubjectCommentsResult BangumiApi::fetchSubjectComments(int subjectId, int limit, int offset) {
    SubjectCommentsResult failed;
    if (subjectId <= 0) {
        failed.error = "invalid subject id";
        return failed;
    }
    if (limit <= 0) limit = 3;
    if (offset < 0) offset = 0;
    HttpRequest req;
    req.method = "GET";
    req.url = "https://next.bgm.tv/p1/subjects/" + std::to_string(subjectId) +
              "/comments?limit=" + std::to_string(limit) +
              "&offset=" + std::to_string(offset);
    req.timeoutSec = 12;
    req.headers = {
        {"Accept", "application/json"},
        {"User-Agent", "KazumiNX"},
    };
    const HttpResponse resp = http_.send(req);
    if (!resp.ok()) {
        failed.error = "subject comments: " +
                       (resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode) : resp.error);
        return failed;
    }
    auto parsed = parseSubjectCommentsJson(resp.body);
    if (!parsed.ok()) {
        failed.error = "subject comments: " + parsed.error;
        return failed;
    }
    return parsed;
}

BangumiMeResult BangumiApi::fetchMe(const std::string& accessToken) {
    BangumiMeResult failed;
    if (accessToken.empty()) {
        failed.error = "empty Bangumi access token";
        return failed;
    }
    HttpRequest req;
    req.method = "GET";
    req.url = "https://api.bgm.tv/v0/me";
    req.timeoutSec = 15;
    req.headers = {
        {"Accept", "application/json"},
        {"Authorization", "Bearer " + accessToken},
        {"User-Agent", "KazumiNX (https://switchbrew.org/wiki/Homebrew_Applications)"},
    };
    const HttpResponse resp = http_.send(req);
    if (!resp.ok()) {
        failed.error = resp.statusCode == 401 ? "令牌无效或已过期（HTTP 401）"
                       : "账号验证失败: " + (resp.error.empty()
                                               ? "HTTP " + std::to_string(resp.statusCode)
                                               : resp.error);
        return failed;
    }
    auto parsed = parseMeJson(resp.body);
    if (!parsed.ok()) {
        failed.error = "账号验证失败: " + parsed.error;
        return failed;
    }
    return parsed;
}

BangumiListResult BangumiApi::searchSubjects(const std::string& keyword, int limit, int offset,
                                             const std::string& sort, double minScore, int year,
                                             int rankMax, int airWeekday,
                                             const std::string& tag,
                                             const std::string& tag2, int rankMin,
                                             int airWeekday2, double maxScore,
                                             int yearTo) {
    // Follow upstream Kazumi's primary route: the official Bangumi API.
    // The search UI passes EchHttpClient here, which sends api.bgm.tv through
    // BoringSSL ECH (pinned Cloudflare IP + crypto.cloudflare.com ECHConfig),
    // exactly like upstream BangumiAcceleration.ech. Plain CurlHttpClient is
    // still accepted for tests/other callers.
    std::string errors;
    HttpRequest apiReq;
    apiReq.method = "POST";
    apiReq.url = "https://api.bgm.tv/v0/search/subjects?limit=" +
                 std::to_string(limit) + "&offset=" + std::to_string(offset < 0 ? 0 : offset);
    // ECH tries two pinned IPs inside this budget; upstream uses ~22s total
    // (12s connect + 12s receive), so don't keep the old 6s curl timeout here.
    apiReq.timeoutSec = 14;
    apiReq.headers = {
        {"Accept", "application/json"},
        {"Content-Type", "application/json"},
    };
    json filter = {{"type", json::array({2})}};
    if (minScore > 0.0 || maxScore > 0.0) {
        json rating = json::array();
        if (minScore > 0.0) {
            char scoreBuf[32];
            std::snprintf(scoreBuf, sizeof(scoreBuf), ">=%.1f", minScore);
            rating.push_back(scoreBuf);
        }
        if (maxScore > 0.0) {
            char scoreBuf[32];
            std::snprintf(scoreBuf, sizeof(scoreBuf), "<=%.1f", maxScore);
            rating.push_back(scoreBuf);
        }
        filter["rating"] = rating;
    }
    if (year > 0 || yearTo > 0) {
        json dates = json::array();
        if (year > 0) {
            char startBuf[32];
            std::snprintf(startBuf, sizeof(startBuf), "%04d-01-01", year);
            dates.push_back(std::string(">=") + startBuf);
        }
        if (yearTo > 0) {
            const int lastYear = year > 0 && yearTo < year ? year : yearTo;
            char endBuf[32];
            std::snprintf(endBuf, sizeof(endBuf), "%04d-01-01", lastYear + 1);
            dates.push_back(std::string("<") + endBuf);
        } else if (year > 0) {
            // Legacy single-year call: constrain both sides even if the caller
            // did not pass the new upper-bound argument.
            char endBuf[32];
            std::snprintf(endBuf, sizeof(endBuf), "%04d-01-01", year + 1);
            dates.push_back(std::string("<") + endBuf);
        }
        filter["air_date"] = dates;
    }
    if (rankMax > 0 || rankMin > 0) {
        json rank = json::array();
        rank.push_back(">=" + std::to_string(rankMin > 0 ? rankMin : 1));
        if (rankMax > 0) rank.push_back("<=" + std::to_string(rankMax));
        filter["rank"] = rank;
    }
    if ((airWeekday >= 1 && airWeekday <= 7) || (airWeekday2 >= 1 && airWeekday2 <= 7)) {
        json weekdays = json::array();
        if (airWeekday >= 1 && airWeekday <= 7) weekdays.push_back(airWeekday);
        if (airWeekday2 >= 1 && airWeekday2 <= 7 && airWeekday2 != airWeekday) {
            weekdays.push_back(airWeekday2);
        }
        filter["air_weekday"] = weekdays;
    }
    if (!tag.empty() || !tag2.empty()) {
        json tags = json::array();
        if (!tag.empty()) tags.push_back(tag);
        if (!tag2.empty() && tag2 != tag) tags.push_back(tag2);
        if (!tags.empty()) filter["tag"] = tags;
    }
    json payload = {
        {"keyword", keyword},
        {"sort", sort.empty() ? "match" : sort},
        {"filter", filter},
    };
    apiReq.body = payload.dump();
    auto apiResp = http_.send(apiReq);
    if (apiResp.ok()) {
        auto parsed = parseSearchJson(apiResp.body);
        if (parsed.ok()) return parsed;
        errors += "api.bgm.tv: " + parsed.error + " | ";
    } else {
        errors += "api.bgm.tv: " +
                  (apiResp.error.empty() ? "HTTP " + std::to_string(apiResp.statusCode)
                                         : apiResp.error) +
                  " | ";
    }

    // Fallback for networks where even ECH/direct api.bgm.tv is unavailable:
    // reachable public bgm.tv HTML search. Not the primary route.
    if (offset > 0) {
        BangumiListResult failed;
        failed.error = errors + "fallback HTML does not support pagination";
        return failed;
    }
    const std::string encoded = encodeSearchKeyword(keyword);
    const std::string htmlHosts[] = {"https://bgm.tv", "https://bangumi.tv"};
    for (const auto& host : htmlHosts) {
        HttpRequest req;
        req.url = host + "/subject_search/" + encoded + "?cat=2";
        req.timeoutSec = 12;
        req.headers = {
            {"Accept", "text/html,application/xhtml+xml"},
            {"Accept-Language", "zh-CN,zh;q=0.9"},
            {"User-Agent",
             "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
             "(KHTML, like Gecko) Chrome/131.0 Safari/537.36"},
        };
        auto resp = http_.send(req);
        if (resp.ok()) {
            auto parsed = parseSearchHtml(resp.body);
            if (parsed.ok()) {
                if (limit > 0 && parsed.items.size() > static_cast<size_t>(limit)) {
                    parsed.items.resize(static_cast<size_t>(limit));
                }
                return parsed;
            }
            // A valid search page without results (or without #browserItemList)
            // means zero hits, not a parser failure.
            if (resp.body.find("Bangumi") != std::string::npos &&
                (parsed.error.find("missing browserItemList") != std::string::npos ||
                 parsed.error.find("contains no items") != std::string::npos)) {
                return BangumiListResult{};
            }
            errors += host + ": " + parsed.error + " | ";
        } else {
            errors += host + ": " +
                      (resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode)
                                          : resp.error) +
                      " | ";
        }
    }
    BangumiListResult failed;
    failed.error = errors;
    return failed;
}

BangumiListResult BangumiApi::parseSearchHtml(const std::string& html) {
    BangumiListResult res;
    const std::string listMarker = "id=\"browserItemList\"";
    const size_t listStart = html.find(listMarker);
    if (listStart == std::string::npos) {
        res.error = "search html missing browserItemList";
        return res;
    }
    size_t listEnd = html.find("</ul>", listStart);
    if (listEnd == std::string::npos) listEnd = html.size();

    const std::string itemMarker = "<li id=\"item_";
    size_t pos = listStart;
    while (true) {
        const size_t li = html.find(itemMarker, pos);
        if (li == std::string::npos || li > listEnd) break;
        const size_t idStart = li + itemMarker.size();
        size_t idEnd = idStart;
        while (idEnd < html.size() && std::isdigit(static_cast<unsigned char>(html[idEnd]))) {
            ++idEnd;
        }
        if (idEnd == idStart) {
            pos = idStart;
            continue;
        }
        const int id = std::atoi(html.substr(idStart, idEnd - idStart).c_str());
        size_t liEnd = html.find("</li>", li);
        if (liEnd == std::string::npos || liEnd > listEnd) liEnd = listEnd;
        const std::string block = html.substr(li, liEnd - li);

        BangumiItem item;
        item.id = id;
        const size_t h3 = block.find("<h3");
        if (h3 != std::string::npos) {
            const size_t a = block.find("<a ", h3);
            if (a != std::string::npos) {
                const size_t gt = block.find('>', a);
                const size_t ae = block.find("</a>", gt == std::string::npos ? a : gt);
                if (gt != std::string::npos && ae != std::string::npos) {
                    item.nameCn = stripTags(block.substr(gt + 1, ae - gt - 1));
                }
            }
            const size_t sm = block.find("<small class=\"grey\">", h3);
            if (sm != std::string::npos) {
                const size_t se = block.find("</small>", sm);
                if (se != std::string::npos) {
                    item.name = stripTags(
                        block.substr(sm + std::string("<small class=\"grey\">").size(),
                                     se - sm - std::string("<small class=\"grey\">").size()));
                }
            }
        }
        const size_t img = block.find("<img ");
        if (img != std::string::npos) {
            const size_t imgEnd = block.find('>', img);
            const std::string tag =
                block.substr(img, imgEnd == std::string::npos ? std::string::npos
                                                              : imgEnd - img + 1);
            std::string src = attrValue(tag, "src");
            if (src.rfind("//", 0) == 0) src = "https:" + src;
            item.coverUrl = src;
        }
        const size_t fade = block.find("class=\"fade\"");
        if (fade != std::string::npos) {
            const size_t gt = block.find('>', fade);
            const size_t end = block.find("</small>", gt == std::string::npos ? fade : gt);
            if (gt != std::string::npos && end != std::string::npos) {
                try {
                    item.ratingScore =
                        std::stod(trimText(block.substr(gt + 1, end - gt - 1)));
                } catch (...) {
                }
            }
        }
        const size_t rankPos = block.find("class=\"rank\"");
        if (rankPos != std::string::npos) {
            const size_t end = block.find("</span>", rankPos);
            if (end != std::string::npos) {
                const std::string rankText = stripTags(block.substr(rankPos, end - rankPos));
                std::string digits;
                for (char c : rankText) {
                    if (std::isdigit(static_cast<unsigned char>(c))) digits.push_back(c);
                }
                if (!digits.empty()) item.rank = std::atoi(digits.c_str());
            }
        }
        if (item.nameCn.empty()) item.nameCn = item.name;
        if (item.id > 0 && !item.displayName().empty()) {
            res.items.push_back(std::move(item));
        }
        pos = liEnd + 5;
    }
    if (res.items.empty()) res.error = "search html contains no items";
    return res;
}

CalendarResult BangumiApi::parseCalendarJson(const std::string& jsonText) {
    CalendarResult res;
    res.days.resize(7);
    try {
        auto root = json::parse(jsonText);
        if (root.is_object()) {
            // next.bgm.tv/p1/calendar format: {"1": [{"subject": {...}}], ...}
            for (int day = 1; day <= 7; ++day) {
                const std::string key = std::to_string(day);
                auto it = root.find(key);
                if (it == root.end() || !it->is_array()) continue;
                for (const auto& entry : *it) {
                    if (!entry.is_object()) continue;
                    auto sit = entry.find("subject");
                    if (sit == entry.end() || !sit->is_object()) continue;
                    auto item = parseSubject(*sit, day);
                    if (item.id != 0 && !item.displayName().empty()) {
                        res.days[static_cast<size_t>(day - 1)].push_back(std::move(item));
                    }
                }
            }
            for (const auto& day : res.days) if (!day.empty()) return res;
            res.error = "empty calendar";
            return res;
        }
        if (root.is_array()) {
            // api.bgm.tv/calendar format: [{"weekday":{"id":1}, "items":[{...}]}]
            for (const auto& group : root) {
                if (!group.is_object()) continue;
                int day = 0;
                if (auto wit = group.find("weekday"); wit != group.end() && wit->is_object()) {
                    day = jsonInt(*wit, "id");
                }
                if (day < 1 || day > 7) continue;
                auto iit = group.find("items");
                if (iit == group.end() || !iit->is_array()) continue;
                for (const auto& entry : *iit) {
                    if (!entry.is_object()) continue;
                    auto item = parseSubject(entry, day);
                    if (item.id != 0 && !item.displayName().empty()) {
                        res.days[static_cast<size_t>(day - 1)].push_back(std::move(item));
                    }
                }
            }
            for (const auto& day : res.days) if (!day.empty()) return res;
            res.error = "empty calendar";
            return res;
        }
        res.error = "calendar json root is neither object nor array";
    } catch (const std::exception& e) {
        res.error = std::string("calendar parse error: ") + e.what();
    }
    return res;
}

BangumiListResult BangumiApi::parseTrendingJson(const std::string& jsonText) {
    BangumiListResult res;
    try {
        auto root = json::parse(jsonText);
        auto it = root.find("data");
        if (it == root.end() || !it->is_array()) {
            res.error = "trending json missing data array";
            return res;
        }
        for (const auto& entry : *it) {
            if (!entry.is_object()) continue;
            const json& subj = (entry.contains("subject") && entry["subject"].is_object())
                                   ? entry["subject"]
                                   : entry;
            auto item = parseSubject(subj);
            if (item.id != 0 && !item.displayName().empty()) {
                res.items.push_back(std::move(item));
            }
        }
        if (res.items.empty()) res.error = "empty trending list";
    } catch (const std::exception& e) {
        res.error = std::string("trending parse error: ") + e.what();
    }
    return res;
}

BangumiListResult BangumiApi::parseSearchJson(const std::string& jsonText) {
    BangumiListResult res;
    try {
        auto root = json::parse(jsonText);
        auto it = root.find("data");
        if (it == root.end() || !it->is_array()) {
            res.error = "search json missing data array";
            return res;
        }
        for (const auto& entry : *it) {
            if (!entry.is_object()) continue;
            auto item = parseSubject(entry);
            if (item.id != 0 && !item.displayName().empty()) {
                res.items.push_back(std::move(item));
            }
        }
    } catch (const std::exception& e) {
        res.error = std::string("search parse error: ") + e.what();
    }
    return res;
}

std::string BangumiApi::rewriteImageMirrorUrl(const std::string& imageUrl) {
    std::string rest;
    if (imageUrl.rfind("https://", 0) == 0) {
        rest = imageUrl.substr(8);
    } else if (imageUrl.rfind("http://", 0) == 0) {
        rest = imageUrl.substr(7);
    } else if (imageUrl.rfind("//", 0) == 0) {
        rest = imageUrl.substr(2);
    } else {
        return imageUrl;
    }
    if (rest.rfind("lain.bgm.tv/", 0) != 0 && rest.rfind("api.bgm.tv/v0/", 0) != 0) {
        return imageUrl;
    }
    return "https://wsrv.nl/?url=" + rest + "&w=240&output=jpg";
}

std::vector<std::string> BangumiApi::imageCandidateUrls(const std::string& imageUrl) {
    std::vector<std::string> out;
    if (imageUrl.empty()) return out;
    std::string rest;
    if (imageUrl.rfind("https://", 0) == 0) {
        rest = imageUrl.substr(8);
    } else if (imageUrl.rfind("http://", 0) == 0) {
        rest = imageUrl.substr(7);
    } else if (imageUrl.rfind("//", 0) == 0) {
        rest = imageUrl.substr(2);
    }
    auto pushUnique = [&out](const std::string& u) {
        for (const auto& s : out) {
            if (s == u) return;
        }
        out.push_back(u);
    };
    const bool bgmRoute = !rest.empty() &&
                          (rest.rfind("lain.bgm.tv/", 0) == 0 ||
                           rest.rfind("api.bgm.tv/v0/", 0) == 0);
    // 直连档只请求原始 URL；镜像档先走三个镜像 CDN，失败后仍回退直连；
    // ECH 档：原始 URL（规范化 https）最先走 ECH 传输，失败后按镜像与直连回退。
    if (bgmRoute && imageAcceleration() == ImageAcceleration::Mirror) {
        // 1. WordPress Photon CDN (non-Cloudflare, works in mainland China + globally)
        pushUnique("https://i0.wp.com/" + rest + "?w=240");
        // 2. wsrv.nl / images.weserv.nl mirrors
        pushUnique("https://wsrv.nl/?url=" + rest + "&w=240&output=jpg");
        pushUnique("https://images.weserv.nl/?url=" + rest + "&w=240&output=jpg");
    }
    if (bgmRoute && imageAcceleration() == ImageAcceleration::Ech) {
        pushUnique("https://" + rest);  // ECH 传输（downloadImage 内按 eligibleHost 判定）
        pushUnique("https://i0.wp.com/" + rest + "?w=240");
        pushUnique("https://wsrv.nl/?url=" + rest + "&w=240&output=jpg");
        pushUnique("https://images.weserv.nl/?url=" + rest + "&w=240&output=jpg");
    }
    pushUnique(imageUrl);
    return out;
}

}  // namespace kazumi
