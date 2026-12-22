#include "core/bangumi_sync.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace kazumi {
namespace {
using nlohmann::json;

std::string headerError(const HttpResponse& resp, const char* what) {
    if (resp.statusCode == 401) return std::string(what) + ": 授权已过期或令牌无效（HTTP 401）";
    if (resp.statusCode == 403) return std::string(what) + ": 令牌缺少收藏写权限（HTTP 403）";
    return std::string(what) + ": " +
           (resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode) : resp.error);
}

}  // namespace

int BangumiSyncApi::p1TypeToLocal(int p1Type) {
    switch (p1Type) {
        case 1: return 1; // wish
        case 2: return 3; // P1 Done -> local 看过
        case 3: return 2; // P1 Doing -> local 在看
        case 4: return 4;
        case 5: return 5;
        default: return 2;
    }
}

int BangumiSyncApi::localTypeToP1(int localType) {
    switch (localType) {
        case 1: return 1;
        case 2: return 3; // local 在看 -> P1 Doing
        case 3: return 2; // local 看过 -> P1 Done
        case 4: return 4;
        case 5: return 5;
        default: return 3;
    }
}

BangumiCollectionPage BangumiSyncApi::parseDoingJson(const std::string& jsonText) {
    BangumiCollectionPage page;
    try {
        json root = json::parse(jsonText);
        const json* rows = nullptr;
        if (root.is_array()) rows = &root;
        else if (root.is_object() && root.contains("data") && root["data"].is_array())
            rows = &root["data"];
        if (!rows) {
            page.error = "收藏响应不是数组";
            return page;
        }
        page.received = static_cast<int>(rows->size());
        if (root.is_object() && root.contains("total") && root["total"].is_number_integer())
            page.total = root["total"].get<int>();
        for (const auto& row : *rows) {
            if (!row.is_object()) continue;
            int id = 0;
            int type = 0;
            if (row.contains("subject_id") && row["subject_id"].is_number_integer())
                id = row["subject_id"].get<int>();
            if (row.contains("subject") && row["subject"].is_object() &&
                row["subject"].contains("id") && row["subject"]["id"].is_number_integer())
                id = row["subject"]["id"].get<int>();
            // next.bgm.tv P1 collections return the subject fields inline.
            if (id == 0 && row.contains("id") && row["id"].is_number_integer())
                id = row["id"].get<int>();
            if (row.contains("type") && row["type"].is_number_integer())
                type = row["type"].get<int>();
            long long updatedAt = 0;
            auto readTime = [&row](const char* key) -> long long {
                if (row.contains(key) && row[key].is_number_integer())
                    return row[key].get<long long>();
                return 0;
            };
            updatedAt = std::max(readTime("updatedAt"), readTime("updated_at"));
            if (row.contains("interest") && row["interest"].is_object()) {
                const auto& interest = row["interest"];
                if (interest.contains("updatedAt") && interest["updatedAt"].is_number_integer())
                    updatedAt = std::max(updatedAt, interest["updatedAt"].get<long long>());
                if (interest.contains("updated_at") && interest["updated_at"].is_number_integer())
                    updatedAt = std::max(updatedAt, interest["updated_at"].get<long long>());
            }
            // All five Bangumi collection statuses count as a favorite here;
            // P1 rows omit type because the endpoint is already filtered.
            if (id > 0 && (type == 0 || (type >= 1 && type <= 5))) {
                page.doingSubjectIds.push_back(id);
                page.updatedAt.push_back(updatedAt);
            }
        }
    } catch (...) {
        page.error = "无法解析 Bangumi 收藏响应";
    }
    return page;
}

BangumiCollectionPage BangumiSyncApi::fetchDoing(const std::string& username,
                                                const std::string& token) {
    BangumiCollectionPage page;
    if (username.empty() || token.empty()) {
        page.error = "Bangumi 账号未授权";
        return page;
    }
    // The legacy api.bgm.tv/v0/users/{name}/collections endpoint returns an
    // empty response on the physical ECH route. The P1 public collection API
    // on next.bgm.tv is the same host that successfully serves comments.
    // Animeko-style five collection buckets. P1 requires a concrete type to
    // know the category, so query each 1..5 and page through every bucket.
    std::vector<int> all;
    std::vector<std::pair<int, int>> entries;
    std::vector<long long> entryUpdatedAt;
    int grandTotal = 0;
    for (int status = 1; status <= 5; ++status) {
        int offset = 0;
        int total = -1;
        while (offset < 5000) {
            HttpRequest req;
            // Authenticated current-user route. The /users/{username}/... variant
            // returned 404 on the live P1 service for our personal token.
            req.url = "https://next.bgm.tv/p1/collections/subjects?limit=50&offset=" +
                      std::to_string(offset) + "&subjectType=2&type=" + std::to_string(status);
            req.timeoutSec = 15;
            req.headers = {{"Accept", "application/json"},
                           {"Authorization", "Bearer " + token},
                           {"Referer", "https://bgm.tv/"},
                           {"Cookie", "chiiNextSessionID=" + token},
                           {"User-Agent", "KazumiNX (https://switchbrew.org/wiki/Homebrew_Applications)"}};
            const HttpResponse resp = http_.send(req);
            if (!resp.ok()) {
                page.error = headerError(resp, "拉取 Bangumi 追番");
                return page;
            }
            BangumiCollectionPage part = parseDoingJson(resp.body);
            if (!part.ok()) return part;
            if (part.received <= 0) break;
            for (size_t i = 0; i < part.doingSubjectIds.size(); ++i) {
                const int id = part.doingSubjectIds[i];
                const long long updatedAt =
                    i < part.updatedAt.size() ? part.updatedAt[i] : 0;
                auto it = std::find_if(entries.begin(), entries.end(),
                                       [id](const auto& e) { return e.first == id; });
                if (it == entries.end()) {
                    entries.emplace_back(id, p1TypeToLocal(status));
                    entryUpdatedAt.push_back(updatedAt);
                    all.push_back(id);
                } else {
                    it->second = p1TypeToLocal(status);
                    const auto index = static_cast<size_t>(it - entries.begin());
                    if (index < entryUpdatedAt.size()) entryUpdatedAt[index] = updatedAt;
                }
            }
            total = part.total;
            offset += part.received;
            if (total < 0 || offset >= total) {
                if (total > 0) grandTotal += total;
                break;
            }
        }
    }
    page.doingSubjectIds = std::move(all);
    page.entries = std::move(entries);
    page.updatedAt = std::move(entryUpdatedAt);
    page.total = grandTotal;
    page.received = static_cast<int>(page.doingSubjectIds.size());
    return page;
}

bool BangumiSyncApi::addDoing(int subjectId, const std::string& token, std::string* error,
                              int type) {
    if (error) error->clear();
    if (subjectId <= 0 || token.empty() || type < 1 || type > 5) {
        if (error) *error = "无效条目或未授权";
        return false;
    }
    HttpRequest req;
    // Reference client BangumiNet writes edits through the official V0 upsert
    // endpoint (POST /v0/users/-/collections/{id}). The P1 PUT route is for
    // page-internal use and was not persisted for this personal-token flow.
    req.method = "POST";
    req.url = "https://api.bgm.tv/v0/users/-/collections/" + std::to_string(subjectId);
    req.timeoutSec = 15;
    req.headers = {{"Accept", "application/json"}, {"Content-Type", "application/json"},
                   {"Authorization", "Bearer " + token},
                   {"User-Agent", "KazumiNX (https://switchbrew.org/wiki/Homebrew_Applications)"}};
    req.body = std::string("{\"type\":") + std::to_string(localTypeToP1(type)) +
               ",\"private\":false,\"tags\":[]}";
    const HttpResponse resp = http_.send(req);
    if (!resp.ok()) {
        if (error) *error = headerError(resp, "上传追番");
        return false;
    }
    return true;
}

bool BangumiSyncApi::removeDoing(int subjectId, const std::string& token, std::string* error) {
    if (error) error->clear();
    if (subjectId <= 0 || token.empty()) {
        if (error) *error = "无效条目或未授权";
        return false;
    }
    HttpRequest req;
    req.method = "DELETE";
    req.url = "https://api.bgm.tv/v0/users/-/collections/" + std::to_string(subjectId);
    req.timeoutSec = 15;
    req.headers = {{"Accept", "application/json"}, {"Authorization", "Bearer " + token},
                   {"User-Agent", "KazumiNX (https://switchbrew.org/wiki/Homebrew_Applications)"}};
    const HttpResponse resp = http_.send(req);
    if (!resp.ok() && resp.statusCode != 404) {
        if (error) *error = headerError(resp, "移除云端追番");
        return false;
    }
    return true;
}

BangumiRemoteSubject BangumiSyncApi::parseSubjectJson(const std::string& jsonText) {
    BangumiRemoteSubject result;
    try {
        const auto root = json::parse(jsonText);
        if (!root.is_object()) { result.error = "条目响应不是对象"; return result; }
        if (root.contains("id") && root["id"].is_number_integer())
            result.item.id = root["id"].get<int>();
        auto str = [&root](const char* key) {
            return root.contains(key) && root[key].is_string() ? root[key].get<std::string>() : std::string{};
        };
        result.item.name = str("name");
        result.item.nameCn = str("name_cn");
        result.item.summary = str("summary");
        if (root.contains("images") && root["images"].is_object()) {
            const auto& images = root["images"];
            if (images.contains("common") && images["common"].is_string())
                result.item.coverUrl = images["common"].get<std::string>();
            else if (images.contains("large") && images["large"].is_string())
                result.item.coverUrl = images["large"].get<std::string>();
        }
        if (root.contains("rating") && root["rating"].is_object() &&
            root["rating"].contains("score") && root["rating"]["score"].is_number())
            result.item.ratingScore = root["rating"]["score"].get<double>();
        if (result.item.id <= 0) result.error = "条目响应缺少 id";
    } catch (...) {
        result.error = "无法解析 Bangumi 条目";
    }
    return result;
}

BangumiRemoteSubject BangumiSyncApi::fetchSubject(int subjectId, const std::string& token) {
    BangumiRemoteSubject result;
    HttpRequest req;
    req.url = "https://api.bgm.tv/v0/subjects/" + std::to_string(subjectId);
    req.timeoutSec = 15;
    req.headers = {{"Accept", "application/json"}, {"Authorization", "Bearer " + token},
                   {"User-Agent", "KazumiNX (https://switchbrew.org/wiki/Homebrew_Applications)"}};
    const HttpResponse resp = http_.send(req);
    if (!resp.ok()) { result.error = headerError(resp, "获取云端追番条目"); return result; }
    return parseSubjectJson(resp.body);
}

}  // namespace kazumi
