#pragma once

#include <string>
#include <vector>

#include "core/http.hpp"

namespace kazumi {

struct BangumiItem {
    int id = 0;
    std::string name;
    std::string nameCn;
    std::string summary;
    std::string airDate;
    int airWeekday = 0;
    int rank = 0;
    double ratingScore = 0.0;
    std::string coverUrl;

    [[nodiscard]] std::string displayName() const {
        return !nameCn.empty() ? nameCn : name;
    }
};

struct CalendarResult {
    // days[0] = Monday ... days[6] = Sunday
    std::vector<std::vector<BangumiItem>> days;
    std::string error;

    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct BangumiListResult {
    std::vector<BangumiItem> items;
    std::string error;

    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct SubjectTag {
    std::string name;
    int count = 0;
};

struct SubjectInfoField {
    std::string key;
    std::vector<std::string> values;
};

struct SubjectDetailResult {
    std::string summary;
    std::vector<SubjectTag> tags;
    std::vector<SubjectInfoField> infobox;
    std::string error;

    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct SubjectCharacter {
    int id = 0;
    std::string name;
    std::string relation;
    std::string imageUrl;
    std::vector<std::string> actors;
};

struct SubjectCharactersResult {
    std::vector<SubjectCharacter> items;
    std::string error;

    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct SubjectRelation {
    std::string relation;
    BangumiItem item;
};

struct SubjectRelationsResult {
    std::vector<SubjectRelation> items;
    std::string error;

    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct SubjectComment {
    int id = 0;
    std::string user;
    std::string content;
    int rate = 0;
};

struct SubjectCommentsResult {
    std::vector<SubjectComment> items;
    int total = 0;
    std::string error;

    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct BangumiUser {
    int id = 0;
    std::string username;
    std::string nickname;
};

struct BangumiMeResult {
    BangumiUser user;
    std::string error;
    [[nodiscard]] bool ok() const { return error.empty(); }
};

class BangumiApi {
public:
    explicit BangumiApi(IHttpClient& http);

    // Kazumi upstream endpoints:
    //   Calendar : https://next.bgm.tv/p1/calendar
    //   Trending : https://next.bgm.tv/p1/trending/subjects?type=2&limit=N
    //   Search   : POST https://api.bgm.tv/v0/search/subjects?limit=N&offset=0
    CalendarResult fetchCalendar();
    BangumiListResult fetchTrending(int limit = 20, const std::string& tag = {}, int offset = 0);
    BangumiListResult searchSubjects(const std::string& keyword, int limit = 20, int offset = 0,
                                    const std::string& sort = "match", double minScore = 0.0,
                                    int year = 0, int rankMax = 0, int airWeekday = 0,
                                    const std::string& tag = {},
                                    const std::string& tag2 = {}, int rankMin = 0,
                                    int airWeekday2 = 0, double maxScore = 0.0,
                                    int yearTo = 0);
    SubjectDetailResult fetchSubjectDetail(int subjectId);
    SubjectCharactersResult fetchSubjectCharacters(int subjectId);
    SubjectRelationsResult fetchSubjectRelations(int subjectId);
    SubjectCommentsResult fetchSubjectComments(int subjectId, int limit = 3, int offset = 0);
    // Verify a user-authorized Bangumi personal access token (Bearer).
    BangumiMeResult fetchMe(const std::string& accessToken);

    // Pure JSON parsers & image mirror helper (host-testable without network)
    static CalendarResult parseCalendarJson(const std::string& jsonText);
    static BangumiListResult parseTrendingJson(const std::string& jsonText);
    static BangumiListResult parseSearchJson(const std::string& jsonText);
    static SubjectDetailResult parseSubjectDetailJson(const std::string& jsonText);
    static SubjectCharactersResult parseSubjectCharactersJson(const std::string& jsonText);
    static SubjectRelationsResult parseSubjectRelationsJson(const std::string& jsonText);
    static SubjectCommentsResult parseSubjectCommentsJson(const std::string& jsonText);
    static BangumiMeResult parseMeJson(const std::string& jsonText);
    // Fallback for networks where api.bgm.tv is unreachable: bgm.tv search HTML.
    static BangumiListResult parseSearchHtml(const std::string& html);
    static std::string rewriteImageMirrorUrl(const std::string& imageUrl);
    static std::vector<std::string> imageCandidateUrls(const std::string& imageUrl);

private:
    IHttpClient& http_;
};

}  // namespace kazumi
