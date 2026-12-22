#pragma once

#include <string>
#include <utility>
#include <vector>

#include "core/bangumi.hpp"
#include "core/http.hpp"

namespace kazumi {

struct BangumiCollectionPage {
    std::vector<int> doingSubjectIds;
    // (subject id, Bangumi collection type 1..5)
    std::vector<std::pair<int, int>> entries;
    // Remote collection modification time (Unix seconds), aligned with entries.
    std::vector<long long> updatedAt;
    int received = 0;
    int total = -1;
    std::string error;
    bool ok() const { return error.empty(); }
};

struct BangumiRemoteSubject {
    BangumiItem item;
    std::string error;
    bool ok() const { return error.empty() && item.id > 0; }
};

// Synchronizes the local "追番" boolean with the authenticated user's subject
// collections. Reads all statuses (so older 想看/看过/搁置/抛弃 are recovered),
// and uploads a newly starred local item as type=2 ("在看").
class BangumiSyncApi {
public:
    explicit BangumiSyncApi(IHttpClient& http) : http_(http) {}
    BangumiCollectionPage fetchDoing(const std::string& username, const std::string& token);
    bool addDoing(int subjectId, const std::string& token, std::string* error = nullptr,
                  int type = 2);
    bool removeDoing(int subjectId, const std::string& token, std::string* error = nullptr);
    BangumiRemoteSubject fetchSubject(int subjectId, const std::string& token);
    // P1 uses 1=wish, 2=done, 3=doing, 4=on-hold, 5=dropped.
    // Kazumi's local/UI canonical order is 1=wish, 2=doing, 3=done.
    static int p1TypeToLocal(int p1Type);
    static int localTypeToP1(int localType);

    static BangumiCollectionPage parseDoingJson(const std::string& jsonText);
    static BangumiRemoteSubject parseSubjectJson(const std::string& jsonText);
private:
    IHttpClient& http_;
};

}  // namespace kazumi
