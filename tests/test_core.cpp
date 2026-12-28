#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>

#include "core/bangumi.hpp"
#include "core/anime_title.hpp"
#include "core/bangumi_sync.hpp"
#include "core/animeko_playback_source.hpp"
#include "core/anikoto_english_source.hpp"
#include "core/animeko_danmaku_parse.hpp"
#include "core/chinese_conversion.hpp"
#include "core/color_emoji_table.hpp"
#include "core/color_emoji_presentation.hpp"
#include "core/color_emoji_sequences.hpp"
#include "core/cover_cache.hpp"
#include "core/danmaku.hpp"
#include "core/danmaku_registry.hpp"
#include "core/danmaku_source.hpp"
#include "core/danmaku_text.hpp"
#include "core/image_accel.hpp"
#include "core/i18n.hpp"
#include "core/player_math.hpp"
#include "core/resolver.hpp"
#include "core/rule_update.hpp"
#include "core/search_range.hpp"
#include "core/sha256.hpp"
#include "core/sha256.hpp"
#include "core/rule_engine.hpp"
#include "core/source_selector.hpp"
#include "core/store.hpp"
#include "core/subtitle_cache.hpp"
#include "core/timeline_filter.hpp"
#include "core/ui_layout.hpp"
#include "core/ui_typography.hpp"
#include "core/ui_theme_tokens.hpp"
#include "core/ui_icons.hpp"
#include "core/ui_material.hpp"
#include "core/log_tail.hpp"

namespace {

int gFailures = 0;

void expect(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        ++gFailures;
    }
}

#define EXPECT(cond) expect((cond), #cond, __LINE__)

class MockHttp : public kazumi::IHttpClient {
public:
    std::string responseBody;
    int statusCode = 200;
    std::string lastUrl;
    std::string lastMethod;
    std::string lastBody;
    kazumi::HeaderList lastHeaders;

    kazumi::HttpResponse send(const kazumi::HttpRequest& req) override {
        lastUrl = req.url;
        lastMethod = req.method;
        lastBody = req.body;
        lastHeaders = req.headers;
        return kazumi::HttpResponse{statusCode, responseBody, ""};
    }
};

void testBangumiFallback() {
    struct FeedHttp : MockHttp {
        bool failKazumiCalendar = true;
        kazumi::HttpResponse send(const kazumi::HttpRequest& req) override {
            if (failKazumiCalendar && req.url.find("/kazumi/v1/calendar/") != std::string::npos) {
                return {503, "", ""};
            }
            if (req.url.starts_with("https://next.bgm.tv/")) {
                if (req.url.ends_with("calendar")) return {200, "{}", ""};
                return {0, "", "TCP timeout"};
            }
            return MockHttp::send(req);
        }
    } http;
    kazumi::BangumiApi api(http);
    http.responseBody = R"([{"weekday":{"id":1},"items":[{"id":1,"name":"A"}]}])";
    EXPECT(api.fetchCalendar().ok());
    EXPECT(http.lastUrl == "https://api.bgm.tv/calendar");
    http.failKazumiCalendar = false;
    EXPECT(api.fetchCalendar().ok());
    EXPECT(http.lastUrl.find("https://api.kazumi.fyi/kazumi/v1/calendar/season") == 0);
    // 真机网络直连超时、ECH图片可用：默认恢复 ECH。
    EXPECT(kazumi::imageAcceleration() == kazumi::ImageAcceleration::Ech);
    // 镜像档（显式设置，不依赖默认档）：三镜像 + 直连回退。
    kazumi::imageAcceleration() = kazumi::ImageAcceleration::Mirror;
    auto candidates = kazumi::BangumiApi::imageCandidateUrls("https://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    EXPECT(candidates.size() == 4);
    EXPECT(candidates[0].starts_with("https://i0.wp.com/lain.bgm.tv/"));
    EXPECT(candidates[1].starts_with("https://wsrv.nl/?url=lain.bgm.tv/"));
    EXPECT(candidates[3] == "https://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    // 直连档：只保留原始 URL；镜像档恢复三镜像 + 直连回退。
    kazumi::imageAcceleration() = kazumi::ImageAcceleration::Direct;
    auto directCandidates =
        kazumi::BangumiApi::imageCandidateUrls("https://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    EXPECT(directCandidates.size() == 1);
    EXPECT(directCandidates[0] == "https://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    EXPECT(std::string(kazumi::imageAccelerationName()) == "direct");
    kazumi::imageAcceleration() = kazumi::ImageAcceleration::Mirror;
    EXPECT(std::string(kazumi::imageAccelerationName()) == "mirror");
    EXPECT(kazumi::BangumiApi::imageCandidateUrls("https://lain.bgm.tv/r/400/pic/cover/l/1.jpg").size() == 4);
    // ECH 档：规范化 https 原始 URL 排第一（ECH 传输），镜像与直连回退其后；去重后仍 4 项。
    kazumi::imageAcceleration() = kazumi::ImageAcceleration::Ech;
    EXPECT(std::string(kazumi::imageAccelerationName()) == "ech");
    auto echCandidates =
        kazumi::BangumiApi::imageCandidateUrls("https://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    EXPECT(echCandidates.size() == 4);
    EXPECT(echCandidates[0] == "https://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    EXPECT(echCandidates[1].starts_with("https://i0.wp.com/lain.bgm.tv/"));
    // 非规范化 URL（http://、//）也会生成 ECH 用的 https 规范化候选，且原始 URL 保留在末尾。
    auto echCandidatesHttp =
        kazumi::BangumiApi::imageCandidateUrls("http://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    EXPECT(echCandidatesHttp.size() == 5);
    EXPECT(echCandidatesHttp[0] == "https://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    EXPECT(echCandidatesHttp[4] == "http://lain.bgm.tv/r/400/pic/cover/l/1.jpg");
    kazumi::imageAcceleration() = kazumi::ImageAcceleration::Mirror;
    http.responseBody = R"({"data":[{"id":2,"name":"B"}]})";
    EXPECT(api.fetchTrending(7).ok());
    EXPECT(http.lastUrl.ends_with("subjects?limit=7"));
    http.statusCode = 503;
    auto result = api.fetchTrending();
    EXPECT(result.error.find("next.bgm.tv: TCP timeout") != std::string::npos);
    EXPECT(result.error.find("api.kazumi.fyi: HTTP 503") != std::string::npos);
    EXPECT(!kazumi::BangumiApi::parseTrendingJson(R"({"data":[]})").ok());
}

void testBangumiCalendar() {
    const std::string sample = R"({
        "1": [
            {
                "subject": {
                    "id": 400602,
                    "name": "Sousou no Frieren",
                    "nameCN": "葬送的芙莉莲",
                    "summary": "勇者一行打倒魔王之后的故事",
                    "date": "2023-09-29",
                    "rating": { "score": 8.6, "rank": 15 },
                    "images": { "common": "https://lain.bgm.tv/pic/cover/c/frieren.jpg" }
                }
            }
        ],
        "5": [
            {
                "subject": {
                    "id": 424883,
                    "name": "Dungeon Meshi",
                    "name_cn": "迷宫饭",
                    "rating": { "score": 8.2, "rank": 80 },
                    "images": { "large": "https://lain.bgm.tv/pic/cover/l/meshi.jpg" }
                }
            }
        ]
    })";

    auto cal = kazumi::BangumiApi::parseCalendarJson(sample);
    EXPECT(cal.ok());
    EXPECT(cal.days.size() == 7);
    EXPECT(cal.days[0].size() == 1);
    EXPECT(cal.days[0][0].id == 400602);
    EXPECT(cal.days[0][0].displayName() == "葬送的芙莉莲");
    EXPECT(cal.days[0][0].airWeekday == 1);
    EXPECT(std::fabs(cal.days[0][0].ratingScore - 8.6) < 0.01);
    EXPECT(cal.days[4].size() == 1);
    EXPECT(cal.days[4][0].displayName() == "迷宫饭");
    EXPECT(cal.days[4][0].coverUrl == "https://lain.bgm.tv/pic/cover/l/meshi.jpg");

    // Legacy api.bgm.tv/calendar array format fallback
    const std::string legacySample = R"([
        {
            "weekday": {"id": 2},
            "items": [
                {
                    "id": 99901,
                    "name": "Legacy Anime",
                    "name_cn": "旧版日历番剧",
                    "rating": {"score": 7.5},
                    "images": {"common": "https://lain.bgm.tv/pic/cover/c/legacy.jpg"}
                }
            ]
        }
    ])";
    auto legacy = kazumi::BangumiApi::parseCalendarJson(legacySample);
    EXPECT(legacy.ok());
    EXPECT(legacy.days[1].size() == 1);
    EXPECT(legacy.days[1][0].displayName() == "旧版日历番剧");

    EXPECT(kazumi::BangumiApi::rewriteImageMirrorUrl("https://lain.bgm.tv/pic/cover/c/abc.jpg") ==
           "https://wsrv.nl/?url=lain.bgm.tv/pic/cover/c/abc.jpg&w=240&output=jpg");
    EXPECT(kazumi::BangumiApi::rewriteImageMirrorUrl("https://example.com/a.jpg") ==
           "https://example.com/a.jpg");
}

void testBangumiTrending() {
    const std::string sample = R"({
        "data": [
            {
                "subject": {
                    "id": 1001,
                    "name": "Test Anime",
                    "nameCN": "测试番剧",
                    "rating": { "score": 7.9, "rank": 120 }
                }
            }
        ]
    })";

    auto res = kazumi::BangumiApi::parseTrendingJson(sample);
    EXPECT(res.ok());
    EXPECT(res.items.size() == 1);
    EXPECT(res.items[0].id == 1001);
    EXPECT(res.items[0].displayName() == "测试番剧");
}

void testBangumiSearchFallback() {
    const std::string html = R"HTML(
        <ul id="browserItemList" class="browserFull browser-list ">
          <li id="item_400602" class="item odd clearit">
            <a href="/subject/400602" class="subjectCover cover"><img src="//lain.bgm.tv/r/400/pic/cover/l/13/c5/400602.jpg" class="cover" /></a>
            <div class="inner">
              <h3><span class="ico_subject_type"></span><a href="/subject/400602" class="l">葬送的&amp;芙莉莲</a> <small class="grey">葬送のフリーレン</small></h3>
              <span class="rank"><small>Rank </small>43</span>
              <p class="rateInfo"><small class="fade">8.5</small></p>
            </div>
          </li>
          <li id="item_515759" class="item even clearit">
            <a href="/subject/515759" class="subjectCover cover"><img src="https://lain.bgm.tv/r/400/pic/cover/l/second.jpg" class="cover" /></a>
            <div class="inner"><h3><a href="/subject/515759" class="l">葬送的芙莉莲 第二季</a></h3></div>
          </li>
        </ul>
    )HTML";
    auto parsed = kazumi::BangumiApi::parseSearchHtml(html);
    EXPECT(parsed.ok());
    EXPECT(parsed.items.size() == 2);
    EXPECT(parsed.items[0].id == 400602);
    EXPECT(parsed.items[0].nameCn == "葬送的&芙莉莲");
    EXPECT(parsed.items[0].name == "葬送のフリーレン");
    EXPECT(parsed.items[0].coverUrl == "https://lain.bgm.tv/r/400/pic/cover/l/13/c5/400602.jpg");
    EXPECT(parsed.items[0].ratingScore > 8.49 && parsed.items[0].ratingScore < 8.51);
    EXPECT(parsed.items[0].rank == 43);
    EXPECT(parsed.items[1].id == 515759);
    EXPECT(parsed.items[1].ratingScore == 0.0);

    struct SearchFallbackHttp : MockHttp {
        std::string html;
        int apiCalls = 0;
        kazumi::HttpResponse send(const kazumi::HttpRequest& req) override {
            lastUrl = req.url;
            if (req.url.find("api.bgm.tv") != std::string::npos) {
                ++apiCalls;
                return {0, "", "TCP timeout"};
            }
            if (req.url.find("bgm.tv/subject_search/") != std::string::npos) {
                return {200, html, ""};
            }
            return {404, "", "unexpected url"};
        }
    };
    SearchFallbackHttp http;
    http.html = html;
    kazumi::BangumiApi api(http);
    auto res = api.searchSubjects("葬送的芙莉莲", 16);
    EXPECT(res.ok());
    EXPECT(res.items.size() == 2);
    EXPECT(http.apiCalls == 1);  // Official API is primary (ECH in the app), HTML is fallback.
    EXPECT(http.lastUrl.find("https://bgm.tv/subject_search/") == 0);
    EXPECT(http.lastUrl.find("%E8%91%AC%E9%80%81") != std::string::npos);
    EXPECT(http.lastUrl.find("?cat=2") != std::string::npos);
    EXPECT(kazumi::BangumiApi::parseSearchHtml("<html><body>no list</body></html>").ok() == false);

    MockHttp okHttp;
    okHttp.responseBody = R"({"data":[{"id":400602,"name":"Sousou no Frieren","nameCN":"葬送的芙莉莲"}]})";
    kazumi::BangumiApi okApi(okHttp);
    auto okRes = okApi.searchSubjects("葬送的芙莉莲", 16);
    EXPECT(okRes.ok() && okRes.items.size() == 1);
    EXPECT(okRes.items[0].id == 400602);
    EXPECT(okHttp.lastMethod == "POST");
    EXPECT(okHttp.lastUrl.find("https://api.bgm.tv/v0/search/subjects?limit=16&offset=0") == 0);
    EXPECT(okHttp.lastBody.find("\"keyword\":\"葬送的芙莉莲\"") != std::string::npos);
    auto okResPage2 = okApi.searchSubjects("葬送的芙莉莲", 16, 32);
    EXPECT(okResPage2.ok());
    EXPECT(okHttp.lastUrl.find("offset=32") != std::string::npos);
    auto okResScore = okApi.searchSubjects("葬送的芙莉莲", 16, 0, "score");
    EXPECT(okResScore.ok());
    EXPECT(okHttp.lastBody.find("\"sort\":\"score\"") != std::string::npos);
    auto okResFiltered = okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0);
    EXPECT(okResFiltered.ok());
    EXPECT(okHttp.lastBody.find("\"sort\":\"heat\"") != std::string::npos);
    EXPECT(okHttp.lastBody.find("\"rating\":[\">=7.0\"]") != std::string::npos);
    auto okResYear = okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2026);
    EXPECT(okResYear.ok());
    EXPECT(okHttp.lastBody.find("\"air_date\":[\">=2026-01-01\",\"<2027-01-01\"]") !=
           std::string::npos);
    auto okResRank = okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2026, 1000);
    EXPECT(okResRank.ok());
    EXPECT(okHttp.lastBody.find("\"rank\":[\">=1\",\"<=1000\"]") != std::string::npos);
    auto okResWeekday =
        okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2026, 1000, 1);
    EXPECT(okResWeekday.ok());
    EXPECT(okHttp.lastBody.find("\"air_weekday\":[1]") != std::string::npos);
    auto okResTag =
        okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2026, 1000, 1, "日常");
    EXPECT(okResTag.ok());
    EXPECT(okHttp.lastBody.find("\"tag\":[\"日常\"]") != std::string::npos);
    auto okResTag2 =
        okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2026, 1000, 1, "日常",
                             "原创");
    EXPECT(okResTag2.ok());
    EXPECT(okHttp.lastBody.find("\"tag\":[\"日常\",\"原创\"]") != std::string::npos);
    auto okResRankMin =
        okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2026, 1000, 1, "日常",
                             "原创", 100);
    EXPECT(okResRankMin.ok());
    EXPECT(okHttp.lastBody.find("\"rank\":[\">=100\",\"<=1000\"]") != std::string::npos);
    auto okResWeekday2 =
        okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2026, 1000, 1, "日常",
                             "原创", 100, 2);
    EXPECT(okResWeekday2.ok());
    EXPECT(okHttp.lastBody.find("\"air_weekday\":[1,2]") != std::string::npos);
    auto okResRange =
        okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 7.0, 2022, 500, 1, "日常",
                             "原创", 100, 2, 8.5, 2024);
    EXPECT(okResRange.ok());
    EXPECT(okHttp.lastBody.find("\"rating\":[\">=7.0\",\"<=8.5\"]") != std::string::npos);
    EXPECT(okHttp.lastBody.find("\"air_date\":[\">=2022-01-01\",\"<2025-01-01\"]") !=
           std::string::npos);
    auto okResOnlyUpper =
        okApi.searchSubjects("葬送的芙莉莲", 16, 0, "heat", 0.0, 0, 0, 0, {}, {}, 0, 0,
                             8.5, 2024);
    EXPECT(okResOnlyUpper.ok());
    EXPECT(okHttp.lastBody.find("\"rating\":[\"<=8.5\"]") != std::string::npos);
    EXPECT(okHttp.lastBody.find("\"air_date\":[\"<2025-01-01\"]") != std::string::npos);
    EXPECT(kazumi::search_range::yearFromProgress(0.0f) == 0);
    EXPECT(kazumi::search_range::yearFromProgress(1.0f) == 2026);
    EXPECT(kazumi::search_range::yearFromProgress(1.0f / 119.0f) == 1908);
    EXPECT(kazumi::search_range::upperYearFromProgress(1.0f) == 0);
    EXPECT(kazumi::search_range::lowerYearProgress(0) == 0.0f);
    EXPECT(kazumi::search_range::upperYearProgress(0) == 1.0f);
    EXPECT(kazumi::search_range::upperYearFromProgress(
               kazumi::search_range::upperYearProgress(2024)) == 2024);
    EXPECT(kazumi::search_range::upperScoreFromProgress(1.0f) == 0.0);
    EXPECT(kazumi::search_range::upperScoreFromProgress(0.9f) == 9.0);
    EXPECT(kazumi::search_range::upperRankFromProgress(1.0f) == 0);
    EXPECT(kazumi::search_range::upperRankFromProgress(0.1f) == 1000);
    EXPECT(std::fabs(kazumi::search_range::scoreFromProgress(0.75f) - 7.5) < 0.001);
    EXPECT(kazumi::search_range::rankFromProgress(0.1f) == 1000);
    EXPECT(kazumi::search_range::rankFromProgress(0.0f) == 0);
    double parsedScore = 0.0;
    EXPECT(kazumi::search_range::parseScore(" 7.55 ", parsedScore));
    EXPECT(std::fabs(parsedScore - 7.6) < 0.001);
    EXPECT(!kazumi::search_range::parseScore("", parsedScore));
    EXPECT(!kazumi::search_range::parseScore("11", parsedScore));
    EXPECT(!kazumi::search_range::parseScore("7.0abc", parsedScore));
    double lowScore = 8.0, highScore = 7.0;
    kazumi::search_range::reconcilePair(lowScore, highScore, true);
    EXPECT(lowScore == 8.0 && highScore == 8.0);
    int lowRank = 100, highRank = 1000;
    kazumi::search_range::reconcilePair(lowRank, highRank, false);
    EXPECT(lowRank == 100 && highRank == 1000);

    MockHttp tagHttp;
    tagHttp.responseBody =
        R"({"data":[{"id":950,"name":"日常分类样本A","nameCN":"日常分类样本A"}]})";
    kazumi::BangumiApi tagApi(tagHttp);
    auto tagRes = tagApi.fetchTrending(20, "日常", 0);
    EXPECT(tagRes.ok() && tagRes.items.size() == 1);
    EXPECT(tagRes.items[0].id == 950);
    EXPECT(tagHttp.lastUrl.find("https://api.kazumi.fyi/kazumi/v1/popular/subjects?") == 0);
    EXPECT(tagHttp.lastUrl.find("tag=%E6%97%A5%E5%B8%B8") != std::string::npos);
    EXPECT(tagHttp.lastUrl.find("limit=20") != std::string::npos);
    EXPECT(tagHttp.lastUrl.find("trending/subjects") == std::string::npos);
    auto offsetTrend = tagApi.fetchTrending(20, {}, 70);
    EXPECT(offsetTrend.ok());
    EXPECT(tagHttp.lastUrl.find("limit=20&offset=70") != std::string::npos);

    MockHttp detailHttp;
    detailHttp.responseBody =
        R"({"id":950,"summary":"详情样本简介","tags":[{"name":"日常","count":1234},{"name":"原创","count":567}],"infobox":[{"key":"导演","value":"测试监督"},{"key":"动画制作","value":"测试制作"},{"key":"话数","value":"12"}]})";
    kazumi::BangumiApi detailApi(detailHttp);
    auto detail = detailApi.fetchSubjectDetail(950);
    EXPECT(detail.ok());
    EXPECT(detail.summary == "详情样本简介");
    EXPECT(detail.tags.size() == 2);
    EXPECT(detail.tags[0].name == "日常");
    EXPECT(detail.tags[0].count == 1234);
    EXPECT(detail.infobox.size() == 3);
    EXPECT(detail.infobox[0].key == "导演");
    EXPECT(detail.infobox[0].values.size() == 1);
    EXPECT(detail.infobox[0].values[0] == "测试监督");
    EXPECT(detailHttp.lastUrl == "https://api.bgm.tv/v0/subjects/950");

    MockHttp characterHttp;
    characterHttp.responseBody =
        R"([{"id":1,"name":"样本角色A","relation":"主角","images":{"grid":"fixture:valid"},"actors":[{"name":"样本声优A"}]},{"id":2,"name":"样本角色B","relation":"配角","actors":[{"name":"样本声优B"},{"name":"样本声优C"}]}])";
    kazumi::BangumiApi characterApi(characterHttp);
    auto characters = characterApi.fetchSubjectCharacters(950);
    EXPECT(characters.ok());
    EXPECT(characters.items.size() == 2);
    EXPECT(characters.items[0].name == "样本角色A");
    EXPECT(characters.items[0].relation == "主角");
    EXPECT(characters.items[0].imageUrl == "fixture:valid");
    EXPECT(characters.items[0].actors.size() == 1);
    EXPECT(characters.items[1].actors.size() == 2);
    EXPECT(characterHttp.lastUrl ==
           "https://api.bgm.tv/v0/subjects/950/characters");

    MockHttp relationHttp;
    relationHttp.responseBody =
        R"([{"id":960,"type":2,"name":"续作样本","name_cn":"续集样本","relation":"续集","images":{"large":"fixture:valid"}},{"id":961,"type":2,"name":"前传样本","name_cn":"","relation":"前传","images":{"large":"fixture:valid"}},{"id":962,"type":1,"name":"书籍样本","name_cn":"","relation":"原作","images":{}}])";
    kazumi::BangumiApi relationApi(relationHttp);
    auto relations = relationApi.fetchSubjectRelations(950);
    EXPECT(relations.ok());
    EXPECT(relations.items.size() == 2);
    EXPECT(relations.items[0].relation == "续集");
    EXPECT(relations.items[0].item.displayName() == "续集样本");
    EXPECT(relations.items[0].item.coverUrl == "fixture:valid");
    EXPECT(relations.items[1].item.displayName() == "前传样本");
    EXPECT(relationHttp.lastUrl == "https://api.bgm.tv/v0/subjects/950/subjects");

    MockHttp commentsHttp;
    commentsHttp.responseBody =
        R"({"total":2,"list":[{"id":1,"user":{"nickname":"样本A"},"rate":8,"comment":"日常分类样本A"},{"id":2,"user":{"username":"userB"},"rate":7,"comment":"日常分类样本B"}]})";
    kazumi::BangumiApi commentsApi(commentsHttp);
    auto comments = commentsApi.fetchSubjectComments(950);
    EXPECT(comments.ok());
    EXPECT(comments.total == 2);
    EXPECT(comments.items.size() == 2);
    EXPECT(comments.items[0].user == "样本A");
    EXPECT(comments.items[0].content == "日常分类样本A");
    EXPECT(comments.items[0].rate == 8);
    EXPECT(comments.items[1].user == "userB");
    EXPECT(comments.items[1].content == "日常分类样本B");
    EXPECT(commentsHttp.lastUrl ==
           "https://next.bgm.tv/p1/subjects/950/comments?limit=3&offset=0");
    auto commentsPage2 = commentsApi.fetchSubjectComments(950, 2, 2);
    EXPECT(commentsPage2.ok());
    EXPECT(commentsHttp.lastUrl ==
           "https://next.bgm.tv/p1/subjects/950/comments?limit=2&offset=2");
}

void testDanmakuParsing() {
    const std::string idJson = R"({"bangumi": {"animeId": 18234}})";
    std::string err;
    EXPECT(kazumi::DanmakuApi::parseDanDanBangumiIdJson(idJson, &err) == 18234);
    EXPECT(err.empty());

    const std::string commentsJson = R"({
        "comments": [
            {"p": "25.50,5,16711680,[BiliBili]", "m": "顶部红字"},
            {"p": "3.12,1,16777215,[Gamer]", "m": "前排打卡"}
        ]
    })";
    auto dm = kazumi::DanmakuApi::parseCommentsJson(commentsJson);
    EXPECT(dm.ok());
    EXPECT(dm.entries.size() == 2);
    // Should be sorted by time ascending
    EXPECT(dm.entries[0].message == "前排打卡");
    EXPECT(dm.entries[0].type == 1);
    EXPECT(dm.entries[0].colorRgb == 0xFFFFFFu);
    EXPECT(dm.entries[1].message == "顶部红字");
    EXPECT(dm.entries[1].type == 5);
    EXPECT(dm.entries[1].colorRgb == 0xFF0000u);

    // 多源架构：搜索解析 + SHA-256 签名向量
    const std::string searchJson = R"({
        "animeList": [
            {"animeId": 111, "animeTitle": "剧场版样本", "type": 1,
             "episodes": [{"episodeId": "1110001", "episodeTitle": "正片"}]},
            {"animeId": 222, "animeTitle": "TV样本", "type": 2,
             "episodes": [
                 {"episodeId": "2220001", "episodeTitle": "第1话"},
                 {"episodeId": "2220002", "episodeTitle": "第2话"}
             ]}
        ]
    })";
    std::vector<kazumi::DanDanAnime> animes;
    EXPECT(kazumi::DanmakuApi::parseSearchEpisodesJson(searchJson, animes, &err));
    EXPECT(err.empty());
    EXPECT(animes.size() == 2);
    EXPECT(animes[1].episodes[1].episodeId == "2220002");

    // danmu_api 公共中转：/search/anime → /bangumi/{id} → /comment/{episodeId}
    const std::string animeSearchJson = R"({
        "animes": [
            {"animeId": 17617, "animeTitle": "葬送的芙莉莲", "type": "tvseries", "episodeCount": 28},
            {"animeId": 18886, "animeTitle": "葬送的芙莉莲 第二季", "type": "tvseries", "episodeCount": 10}
        ]
    })";
    std::vector<kazumi::DanDanAnime> animeList;
    EXPECT(kazumi::DanmakuApi::parseSearchAnimeJson(animeSearchJson, animeList, &err));
    EXPECT(animeList.size() == 2);
    EXPECT(animeList[0].animeId == 17617);
    EXPECT(animeList[0].type == 2);
    EXPECT(animeList[0].episodeCount == 28);
    EXPECT(animeList[1].animeTitle == "葬送的芙莉莲 第二季");

    const std::string mirrorBangumiJson = R"({
        "bangumi": {"episodes": [
            {"episodeId": 188860001, "episodeTitle": "第29话 那我们走吧", "episodeNumber": "29"},
            {"episodeId": 188860002, "episodeTitle": "第30话 南方勇者", "episodeNumber": "30"},
            {"episodeId": 188869101, "episodeTitle": "Opening", "episodeNumber": "C1"}
        ]}
    })";
    std::vector<kazumi::DanDanEpisode> mirrorEpisodes;
    EXPECT(kazumi::DanmakuApi::parseBangumiEpisodesJson(mirrorBangumiJson, mirrorEpisodes, &err));
    EXPECT(mirrorEpisodes.size() == 3);
    EXPECT(mirrorEpisodes[0].episodeId == "188860001");
    EXPECT(mirrorEpisodes[0].episodeNumber == "29");
    EXPECT(mirrorEpisodes[1].episodeTitle == "第30话 南方勇者");

    MockHttp mirrorHttp;
    kazumi::DanmakuApi mirrorApi(mirrorHttp);
    mirrorApi.setBaseUrl("https://mirror.test/");
    EXPECT(!mirrorApi.hasCredentials());
    mirrorHttp.responseBody = animeSearchJson;
    std::vector<kazumi::DanDanAnime> viaApi;
    EXPECT(mirrorApi.searchAnime("葬送的芙莉莲", viaApi, &err));
    EXPECT(viaApi.size() == 2);
    EXPECT(mirrorHttp.lastUrl.find("https://mirror.test/api/v2/search/anime?keyword=") == 0);
    bool hasAuthHeader = false;
    for (const auto& [k, v] : mirrorHttp.lastHeaders) {
        if (k == "X-AppId" || k == "X-Signature") hasAuthHeader = true;
    }
    EXPECT(!hasAuthHeader);
    mirrorHttp.responseBody = mirrorBangumiJson;
    std::vector<kazumi::DanDanEpisode> viaEpisodes;
    EXPECT(mirrorApi.fetchEpisodes(18886, viaEpisodes, &err));
    EXPECT(viaEpisodes.size() == 3);
    EXPECT(mirrorHttp.lastUrl == "https://mirror.test/api/v2/bangumi/18886");

    // FIPS 180-4 标准向量
    EXPECT(kazumi::sha256Hex("abc") ==
           "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    // HMAC 风格签名路径用 base64 输出：64 字节摘要 → 44 字符（含 '='）
    EXPECT(kazumi::sha256Base64("abc").size() == 44);
    EXPECT(kazumi::sha256Base64("abc").back() == '=');

    // 注册表编排：第一源全失败 → 第二源搜索命中；全失败 → "无匹配"
    struct FakeSource : kazumi::IDanmakuSource {
        bool failAll = true;
        std::string name_ = "Fake";
        const char* name() const override { return name_.c_str(); }
        bool matchByBgmId(int, int, kazumi::DanmakuMatch&, std::string* error) override {
            if (error) *error = "bgm mapping failed";
            return false;
        }
        bool searchByTitle(const std::string&, int, kazumi::DanmakuMatch& out,
                           std::string* error) override {
            if (failAll) {
                if (error) *error = "search failed";
                return false;
            }
            out.episodeId = "2220002";
            out.animeTitle = "TV样本";
            return true;
        }
        kazumi::DanmakuResult fetchComments(const kazumi::DanmakuMatch&,
                                            std::string*) override {
            kazumi::DanmakuResult r;
            kazumi::DanmakuEntry e;
            e.time = 1.0;
            e.message = "hello";
            r.entries.push_back(e);
            return r;
        }
    };
    auto bad = std::make_shared<FakeSource>();
    bad->failAll = true;
    auto good = std::make_shared<FakeSource>();
    good->failAll = false;
    good->name_ = "Fake2";

    auto r1 = kazumi::DanmakuSourceRegistry::loadWith({bad}, 42, 1, "样本");
    EXPECT(!r1.ok());
    EXPECT(r1.sourceName == "无匹配");
    EXPECT(r1.sourceError.find("Fake: bgm mapping failed") != std::string::npos);
    EXPECT(r1.sourceError.find("search failed") != std::string::npos);

    auto r2 = kazumi::DanmakuSourceRegistry::loadWith({bad, good}, 42, 1, "样本");
    EXPECT(r2.ok());
    EXPECT(r2.sourceName == "Fake2");
    EXPECT(r2.result.entries.size() == 1);
    auto orderedMirror = kazumi::DanmakuSourceRegistry::orderForMode({bad, good}, 2);
    EXPECT(orderedMirror.size() == 2);
    EXPECT(orderedMirror[0] == good);
    EXPECT(orderedMirror[1] == bad);
    auto orderedAuto = kazumi::DanmakuSourceRegistry::orderForMode({bad, good}, 0);
    EXPECT(orderedAuto[0] == bad);
    EXPECT(orderedAuto[1] == good);

    // 自动模式（0）合并所有可用源、按时间排序、跨源精确去重；优先源模式仍只取首个。
    struct MergeFake : kazumi::IDanmakuSource {
        std::string name_;
        std::vector<kazumi::DanmakuEntry> entries_;
        const char* name() const override { return name_.c_str(); }
        bool matchByBgmId(int, int, kazumi::DanmakuMatch&, std::string*) override {
            return false;
        }
        bool searchByTitle(const std::string&, int, kazumi::DanmakuMatch& m,
                           std::string*) override {
            m.episodeId = "ep";
            return true;
        }
        kazumi::DanmakuResult fetchComments(const kazumi::DanmakuMatch&,
                                            std::string*) override {
            kazumi::DanmakuResult r;
            r.entries = entries_;
            return r;
        }
    };
    auto a = std::make_shared<MergeFake>();
    a->name_ = "主源";
    a->entries_.push_back(kazumi::DanmakuEntry{0.5, 1, 0xFFFFFF, "💀💀", ""});
    a->entries_.push_back(kazumi::DanmakuEntry{2.0, 1, 0xFFFFFF, "共同弹幕", ""});
    a->entries_.push_back(kazumi::DanmakuEntry{1.0, 1, 0xFFFFFF, "主源独有😁", ""});
    auto b = std::make_shared<MergeFake>();
    b->name_ = "中转";
    b->entries_.push_back(kazumi::DanmakuEntry{2.0, 1, 0xFFFFFF, "共同弹幕", ""});
    b->entries_.push_back(kazumi::DanmakuEntry{3.0, 4, 0xFF0000, "中转独有", ""});
    auto merged = kazumi::DanmakuSourceRegistry::loadModeWith({bad, a, b}, 42, 1, "样本", 0);
    EXPECT(merged.ok());
    EXPECT(merged.sourceName == "合并·主源+中转");
    EXPECT(merged.result.entries.size() == 3);
    if (merged.result.entries.size() == 3) {
        EXPECT(merged.result.entries[0].message == "主源独有");
        EXPECT(merged.result.entries[1].message == "共同弹幕");
        EXPECT(merged.result.entries[2].message == "中转独有");
    }
    // 只有中转可用时，自动合并退化为该源且不标"合并"。
    auto single = kazumi::DanmakuSourceRegistry::loadModeWith({bad, b}, 42, 1, "样本", 0);
    EXPECT(single.ok() && single.sourceName == "中转" && single.result.entries.size() == 2);
    // 优先主源仍是首个成功源，便于用户明确偏好时保留旧行为。
    auto pref = kazumi::DanmakuSourceRegistry::loadModeWith({bad, a, b}, 42, 1, "样本", 1);
    EXPECT(pref.ok() && pref.sourceName == "主源" && pref.result.entries.size() == 2);
    // Language anchoring for danmaku: English keeps only English entries;
    // Traditional Chinese converts the same pool instead of forcing simplified.
    auto languagePool = std::make_shared<MergeFake>();
    languagePool->name_ = "语言源";
    languagePool->entries_.push_back(kazumi::DanmakuEntry{1.0, 1, 0xFFFFFF, "Hello there!", ""});
    languagePool->entries_.push_back(kazumi::DanmakuEntry{2.0, 1, 0xFFFFFF, "简体", ""});
    languagePool->entries_.push_back(kazumi::DanmakuEntry{3.0, 1, 0xFFFFFF, "Mixed 中文", ""});
    kazumi::setUiLanguage(kazumi::UiLanguage::English);
    auto englishOnly = kazumi::DanmakuSourceRegistry::loadModeWith({languagePool}, 42, 1, "样本", 0);
    EXPECT(englishOnly.ok() && englishOnly.result.entries.size() == 1);
    if (!englishOnly.result.entries.empty()) {
        EXPECT(englishOnly.result.entries[0].message == "Hello there!");
    }
    kazumi::setUiLanguage(kazumi::UiLanguage::ZhHant);
    auto traditional = kazumi::DanmakuSourceRegistry::loadModeWith({languagePool}, 42, 1, "样本", 0);
    EXPECT(traditional.ok() && traditional.result.entries.size() == 3);
    if (!traditional.result.entries.empty()) {
        EXPECT(traditional.result.entries[1].message == "簡體");
    }
    kazumi::setUiLanguage(kazumi::UiLanguage::ZhHans);
    // 弹幕请求转换为简体中文（chConvert=1）。
    mirrorHttp.responseBody = R"({"comments":[]})";
    mirrorHttp.lastUrl.clear();
    (void)mirrorApi.fetchCommentsByEpisodeId("193080001");
    EXPECT(mirrorHttp.lastUrl.find("/api/v2/comment/193080001") != std::string::npos);
    EXPECT(mirrorHttp.lastUrl.find("chConvert=1") != std::string::npos);

    // 封面缓存：FIFO 容量淘汰 + 键值正确性（淘汰后重取未命中，不串图）
    kazumi::CoverCache cache(64);
    std::vector<uint8_t> blob(1024, 0xAB);
    for (int i = 0; i < 66; ++i) {
        blob[0] = static_cast<uint8_t>(i);
        cache.put("cover-" + std::to_string(i), blob);
    }
    EXPECT(cache.size() == 64);
    std::vector<uint8_t> out;
    EXPECT(!cache.get("cover-0", out));  // 最早 2 项被逐出
    EXPECT(!cache.get("cover-1", out));
    EXPECT(cache.get("cover-2", out));   // 第 3 项起保留
    EXPECT(out[0] == 2);
    EXPECT(cache.get("cover-65", out));  // 最新项保留
    EXPECT(out[0] == 65);
    // 覆盖写不产生重复键
    blob[0] = 0xEE;
    cache.put("cover-65", blob);
    EXPECT(cache.size() == 64);
    EXPECT(cache.get("cover-65", out));
    EXPECT(out[0] == 0xEE);

    // Byte-bounded cover cache for the My-page MB setting.
    kazumi::ByteCoverCache bounded(10);
    std::vector<uint8_t> four(4, 0x42);
    bounded.put("a", four);
    bounded.put("b", four);
    EXPECT(bounded.size() == 2 && bounded.usedBytes() == 8);
    bounded.setCapacityBytes(4);
    EXPECT(bounded.size() == 1 && bounded.usedBytes() == 4);
    EXPECT(!bounded.get("a", out) && bounded.get("b", out));
    bounded.setCapacityBytes(0);
    EXPECT(bounded.size() == 0 && bounded.usedBytes() == 0);
    bounded.put("c", four);
    EXPECT(bounded.size() == 0);
    bounded.setCapacityBytes(20ull * 1024ull * 1024ull);
    EXPECT(bounded.capacityBytes() == 20ull * 1024ull * 1024ull);
}

void testStaticResolver() {
    const std::string playerAaaaHtml = R"(
        <script>var player_aaaa={"flag":"play","encrypt":0,"url":"https:\/\/cdn.example.com\/ep1\/index.m3u8","url_next":""}</script>
    )";
    EXPECT(kazumi::StaticHtmlResolver::extractMediaUrl(playerAaaaHtml) ==
           "https://cdn.example.com/ep1/index.m3u8");

    // MacCMS encrypt=1 wraps the real URL in percent-encoding.
    const std::string encryptedPlayerAaaa = R"(
        <script>var player_aaaa={"encrypt":1,"url":"%68%74%74%70%73%3A%2F%2Fcdn.example%2Fenc%2Findex.m3u8"}</script>
    )";
    EXPECT(kazumi::StaticHtmlResolver::extractMediaUrl(encryptedPlayerAaaa) ==
           "https://cdn.example/enc/index.m3u8");

    const std::string protoRelHtml = R"(
        <script>const src = "//cdn.test.cc/2026/video/index.m3u8?token=abc";</script>
    )";
    EXPECT(kazumi::StaticHtmlResolver::extractMediaUrl(protoRelHtml) ==
           "https://cdn.test.cc/2026/video/index.m3u8?token=abc");

    MockHttp http;
    http.responseBody = playerAaaaHtml;
    kazumi::CompositeResolver chain;
    chain.add(std::make_unique<kazumi::StaticHtmlResolver>(http));
    auto stream = chain.resolve("https://site.example/play/1-1.html");
    EXPECT(stream.ok());
    EXPECT(stream.url == "https://cdn.example.com/ep1/index.m3u8");
    EXPECT(stream.resolverName == "static-html");
}

void testRuleEngine() {
    const std::string ruleJson = R"({
        "name": "MXdm",
        "baseURL": "https://www.dcc3.com",
        "searchURL": "https://www.dcc3.com/search/?wd=@keyword",
        "searchList": "//div[@class='module-search-item']",
        "searchName": "//h3/a",
        "searchResult": "//h3/a/@href",
        "chapterRoads": "//div[@class='scroll-content']",
        "chapterResult": "//a"
    })";
    auto parsed = kazumi::RuleEngine::parseRuleJson(ruleJson);
    EXPECT(parsed.ok());
    EXPECT(parsed.rule.name == "MXdm");
    EXPECT(kazumi::RuleEngine::resolveUrl("https://www.mgnacg.com/media/", "/media/bangumi/1") ==
           "https://www.mgnacg.com/media/bangumi/1");
    EXPECT(kazumi::RuleEngine::resolveUrl("https://www.mgnacg.com/media/", "bangumi/1") ==
           "https://www.mgnacg.com/media/bangumi/1");
    EXPECT(kazumi::RuleEngine::resolveUrl("https://x.test/a/b?x=1", "c") ==
           "https://x.test/a/c");

    const std::string searchHtml = R"(
        <div class="module-search-item"><h3><a href="/detail/18338/">葬送的芙莉莲</a></h3></div>
        <div class="module-search-item"><h3><a href="/detail/18339/">芙莉莲 特别篇</a></h3></div>
    )";
    auto sr = kazumi::RuleEngine::parseSearchHtml(parsed.rule, searchHtml);
    EXPECT(sr.ok());
    EXPECT(sr.hits.size() == 2);
    EXPECT(sr.hits[0].title == "葬送的芙莉莲");
    EXPECT(sr.hits[0].detailUrl == "https://www.dcc3.com/detail/18338/");
    auto legacy = parsed.rule;
    legacy.searchResult = "//h3/a";
    auto links = kazumi::RuleEngine::parseSearchHtml(legacy, searchHtml);
    EXPECT(links.hits.size() == 2 && links.hits[0].detailUrl == sr.hits[0].detailUrl);

    const std::string detailHtml = R"(
        <div class="scroll-content">
            <a href="/play/18338-1-1/">第01集</a>
            <a href="/play/18338-1-2/">第02集</a>
        </div>
        <div class="scroll-content">
            <a href="/play/18338-2-1/">第01集(备用)</a>
        </div>
    )";
    auto rr = kazumi::RuleEngine::parseRoadsHtml(parsed.rule, detailHtml);
    EXPECT(rr.ok());
    EXPECT(rr.roads.size() == 2);
    EXPECT(rr.roads[0].name == "播放线路1");
    EXPECT(rr.roads[0].episodes.size() == 2);
    EXPECT(rr.roads[0].episodes[1].playUrl == "https://www.dcc3.com/play/18338-1-2/");
    EXPECT(rr.roads[1].episodes.size() == 1);
}

void testKazumiApiRule() {
    // Current KazumiRules API-level 10 rule shape: API search + delimited API chapters.
    const std::string cyfzJson = R"({
        "api": "10", "name": "cyfz", "baseURL": "https://www.cyfz.org",
        "searchMode": "api", "chapterMode": "api",
        "searchURL": "", "searchList": "", "searchName": "", "searchResult": "",
        "chapterRoads": "", "chapterResult": "",
        "searchApiConfig": {
            "request": {"method": "GET", "url": "https://www.cyfz.org/index.php/ajax/suggest",
                        "query": {"mid": "1", "wd": "@keyword", "limit": "30"}},
            "listPath": "$.list[*]", "namePath": "$.name", "sourcePath": "$.id"
        },
        "chapterApiConfig": {
            "request": {"method": "GET", "url": "https://www.cyfz.org/api.php/app/video_detail",
                        "query": {"id": "@source"}},
            "format": "delimited",
            "roadNamesPath": "$.data.vod_play_from",
            "roadEpisodesPath": "$.data.vod_play_url",
            "roadSeparator": "$$$", "episodeSeparator": "#", "fieldSeparator": "$",
            "episodePage": {"url": "https://www.cyfz.org/vodplay/@source-@episodeNumber-@roadNumber.html",
                            "query": {}}
        }
    })";
    auto parsed = kazumi::RuleEngine::parseRuleJson(cyfzJson);
    EXPECT(parsed.ok());
    EXPECT(parsed.rule.searchMode == "api");
    EXPECT(parsed.rule.chapterMode == "api");
    EXPECT(parsed.rule.chapterApiConfig.format == "delimited");
    EXPECT(parsed.rule.chapterApiConfig.episodePage.url.find("@episodeNumber") != std::string::npos);

    MockHttp http;
    kazumi::RuleEngine engine(http);
    http.responseBody = R"({"list":[{"id":101,"name":"葬送的芙莉莲"},{"id":102,"name":"别的番"}]})";
    auto sr = engine.search(parsed.rule, "葬送的芙莉莲");
    EXPECT(sr.ok());
    EXPECT(sr.hits.size() == 2);
    EXPECT(sr.hits[0].title == "葬送的芙莉莲");
    EXPECT(sr.hits[0].detailUrl == "101");
    EXPECT(http.lastMethod == "GET");
    EXPECT(http.lastUrl.find("https://www.cyfz.org/index.php/ajax/suggest?") == 0);
    EXPECT(http.lastUrl.find("mid=1") != std::string::npos);
    EXPECT(http.lastUrl.find("wd=%E8%91%AC") != std::string::npos);
    EXPECT(http.lastUrl.find("limit=30") != std::string::npos);

    http.responseBody = R"({"data":{"vod_play_from":"线路A$$$线路B","vod_play_url":"第01集$https://cdn.example/a1.m3u8#第02集$https://cdn.example/a2.m3u8$$$第01集$https://cdn.example/b1.m3u8"}})";
    auto rr = engine.fetchRoads(parsed.rule, "101");
    EXPECT(rr.ok());
    EXPECT(rr.roads.size() == 2);
    EXPECT(rr.roads[0].name == "线路A");
    EXPECT(rr.roads[1].name == "线路B");
    EXPECT(rr.roads[0].episodes.size() == 2);
    EXPECT(rr.roads[1].episodes.size() == 1);
    EXPECT(rr.roads[0].episodes[0].title == "第01集");
    EXPECT(rr.roads[0].episodes[0].playUrl == "https://www.cyfz.org/vodplay/101-1-1.html");
    EXPECT(rr.roads[0].episodes[1].playUrl == "https://www.cyfz.org/vodplay/101-2-1.html");
    EXPECT(rr.roads[1].episodes[0].playUrl == "https://www.cyfz.org/vodplay/101-1-2.html");
    EXPECT(http.lastUrl.find("https://www.cyfz.org/api.php/app/video_detail?") == 0);
    EXPECT(http.lastUrl.find("id=101") != std::string::npos);

    // POST JSON API search + nested chapters + templated episode page with merged query.
    const std::string nestedJson = R"({
        "api": "10", "name": "zakoway", "baseURL": "https://zakoway.com",
        "searchMode": "api", "chapterMode": "api",
        "searchApiConfig": {
            "request": {"method": "POST", "url": "https://api.example/v0/search/subjects",
                        "headers": {"Accept": "application/json", "Content-Type": "application/json"},
                        "query": {"limit": 30}, "bodyType": "json",
                        "body": {"keyword": "@keyword", "sort": "match", "filter": {"type": [2]}}},
            "listPath": "$.data[*]", "namePath": "$.name_cn", "sourcePath": "$.id"
        },
        "chapterApiConfig": {
            "request": {"method": "GET", "url": "https://api.example/v0/episodes",
                        "query": {"subject_id": "@source", "type": 0, "limit": 1000}},
            "format": "nested", "roadsPath": "", "roadNamePath": "",
            "episodesPath": "$.data[*]", "episodeNamePath": "$.sort", "episodeUrlPath": "$.sort",
            "episodePage": {"url": "https://zakoway.com/subject/@source", "query": {"ep": "@episodeUrl"}}
        }
    })";
    auto nested = kazumi::RuleEngine::parseRuleJson(nestedJson);
    EXPECT(nested.ok());
    EXPECT(nested.rule.searchApiConfig.request.method == "POST");
    EXPECT(nested.rule.searchApiConfig.request.bodyType == "json");
    EXPECT(nested.rule.chapterApiConfig.format == "nested");
    http.responseBody = R"({"data":[{"id":7,"name_cn":"葬送的芙莉莲"}]})";
    auto nsr = engine.search(nested.rule, "葬送的芙莉莲");
    EXPECT(nsr.ok());
    EXPECT(nsr.hits.size() == 1);
    EXPECT(nsr.hits[0].title == "葬送的芙莉莲");
    EXPECT(nsr.hits[0].detailUrl == "7");
    EXPECT(http.lastMethod == "POST");
    EXPECT(http.lastUrl.find("limit=30") != std::string::npos);
    EXPECT(http.lastBody.find("\"keyword\":\"葬送的芙莉莲\"") != std::string::npos);
    EXPECT(http.lastBody.find("\"type\":[2]") != std::string::npos);
    bool hasJsonContentType = false;
    for (const auto& [key, value] : http.lastHeaders) {
        if (key == "Content-Type" && value == "application/json") hasJsonContentType = true;
    }
    EXPECT(hasJsonContentType);

    http.responseBody = R"({"data":[{"sort":1},{"sort":2}]})";
    auto nrr = engine.fetchRoads(nested.rule, "7");
    EXPECT(nrr.ok());
    EXPECT(nrr.roads.size() == 1);
    EXPECT(nrr.roads[0].name == "播放线路1");
    EXPECT(nrr.roads[0].episodes.size() == 2);
    EXPECT(nrr.roads[0].episodes[0].title == "1");
    EXPECT(nrr.roads[0].episodes[0].playUrl == "https://zakoway.com/subject/7?ep=1");
    EXPECT(nrr.roads[0].episodes[1].playUrl == "https://zakoway.com/subject/7?ep=2");
    EXPECT(http.lastUrl.find("subject_id=7") != std::string::npos);
    EXPECT(http.lastUrl.find("type=0") != std::string::npos);

    // API search with sourceTemplate + XPath chapters (mixed modes).
    const std::string mixedJson = R"({
        "name": "moonci", "baseURL": "https://m.example/",
        "searchMode": "api", "chapterMode": "xpath",
        "searchApiConfig": {"request": {"url": "https://m.example/api", "query": {"wd": "@keyword"}},
            "listPath": "$.list[*]", "namePath": "$.name", "sourcePath": "$.id",
            "sourceTemplate": "https://m.example/anime/@source.html"},
        "chapterRoads": "//div[@class='eps']", "chapterResult": "//a"
    })";
    auto mixed = kazumi::RuleEngine::parseRuleJson(mixedJson);
    EXPECT(mixed.ok());
    EXPECT(mixed.rule.chapterMode == "xpath");
    auto msr = kazumi::RuleEngine::parseApiSearchJson(
        mixed.rule, R"({"list":[{"id":42,"name":"A"}]})");
    EXPECT(msr.ok() && msr.hits.size() == 1);
    EXPECT(msr.hits[0].detailUrl == "https://m.example/anime/42.html");

    auto badPath = parsed.rule;
    badPath.searchApiConfig.listPath = "list[*]";
    auto bad = kazumi::RuleEngine::parseApiSearchJson(badPath, "{}");
    EXPECT(!bad.ok());
    EXPECT(bad.error.find("JSONPath") != std::string::npos);
}

void testXPathCompatibility() {
    const std::string ruleJson = R"({
        "name": "X", "baseURL": "https://x.test",
        "searchURL": "https://x.test/search?q=@keyword",
        "searchList": "//section", "searchName": "//h3/a", "searchResult": "//h3/a",
        "chapterRoads": "//div[starts-with(@id, 'playlist')][contains(@class, 'lists-box')]",
        "chapterResult": ".//a[contains(@href, '/index.php/vod/play/')]"
    })";
    auto parsed = kazumi::RuleEngine::parseRuleJson(ruleJson);
    EXPECT(parsed.ok());

    // `//div[2]` is positional per parent, so two sections yield two matches.
    auto positional = parsed.rule;
    positional.searchList = "//div[2]";
    positional.searchName = "./a";
    positional.searchResult = "./a";
    const std::string positionalHtml = R"(
        <section><div><a href="/wrong1">x</a></div><div><a href="/right1">A</a></div></section>
        <section><div><a href="/wrong2">y</a></div><div><a href="/right2">B</a></div></section>
    )";
    auto pr = kazumi::RuleEngine::parseSearchHtml(positional, positionalHtml);
    EXPECT(pr.ok());
    EXPECT(pr.hits.size() == 2);
    EXPECT(pr.hits[0].title == "A");
    EXPECT(pr.hits[1].title == "B");
    EXPECT(pr.hits[0].detailUrl == "https://x.test/right1");
    EXPECT(pr.hits[1].detailUrl == "https://x.test/right2");

    // `.` as searchResult returns the matched anchor's href.
    auto selfLink = parsed.rule;
    selfLink.searchList = "//a[@class='card']";
    selfLink.searchName = "//span";
    selfLink.searchResult = ".";
    auto sr = kazumi::RuleEngine::parseSearchHtml(
        selfLink, R"(<a class="card" href="/v/9"><span>卡片</span></a>)");
    EXPECT(sr.ok() && sr.hits.size() == 1);
    EXPECT(sr.hits[0].detailUrl == "https://x.test/v/9");
    EXPECT(sr.hits[0].title == "卡片");

    // Union fallback (`... | //a`) must still return the anchors.
    auto unionRule = parsed.rule;
    unionRule.chapterRoads = "//div[@class='eps']";
    unionRule.chapterResult =
        "//button/ancestor::html//link[@rel='canonical'] | //a";
    auto ur = kazumi::RuleEngine::parseRoadsHtml(
        unionRule,
        R"(<div class="eps"><button>x</button><a href="/p/1">1</a><a href="/p/2">2</a></div>)");
    EXPECT(ur.ok());
    EXPECT(ur.roads.size() == 1);
    EXPECT(ur.roads[0].episodes.size() == 2);
    EXPECT(ur.roads[0].episodes[1].playUrl == "https://x.test/p/2");

    // Combined predicates: starts-with + contains on the same element.
    auto combined = kazumi::RuleEngine::parseRoadsHtml(
        parsed.rule,
        R"(<div id="playlist-1" class="lists-box"><a href="/index.php/vod/play/1-1.html">第1集</a><a href="/other">忽略</a></div>
           <div id="playlist-2" class="no"><a href="/index.php/vod/play/2-1.html">错误</a></div>
           <div id="other" class="lists-box"><a href="/index.php/vod/play/3-1.html">错误2</a></div>)");
    EXPECT(combined.ok());
    EXPECT(combined.roads.size() == 1);
    EXPECT(combined.roads[0].episodes.size() == 1);
    EXPECT(combined.roads[0].episodes[0].playUrl == "https://x.test/index.php/vod/play/1-1.html");
}

void testEpisodeOrderNormalization() {
    using namespace kazumi;
    EXPECT(episodeNumberFromTitle("5") == 5);
    EXPECT(episodeNumberFromTitle(" 第05集 ") == 5);
    EXPECT(episodeNumberFromTitle("第01话 我们的故事") == 1);
    EXPECT(episodeNumberFromTitle("EP07") == 7);
    EXPECT(episodeNumberFromTitle("86-不存在的战区-") == 0);
    EXPECT(episodeNumberFromTitle("特别篇") == 0);

    // DM84 lists newest-first (11,10,...,1) with bare numeric link text.
    RuleParseResult parsed = RuleEngine::parseRuleJson(R"({
        "name": "DM84", "baseURL": "https://dm84.top/",
        "searchURL": "https://dm84.top/s----------.html?wd=@keyword",
        "searchList": "//ul[@class='v_list']/li", "searchName": "//a[@class='title']",
        "searchResult": "//a[@class='title']",
        "chapterRoads": "//div[@id='play_list']/ul", "chapterResult": "//a"
    })");
    EXPECT(parsed.ok());
    std::string html = "<div id='play_list'><ul>";
    for (int n = 11; n >= 1; --n) {
        html += "<li><a href='/p/6290-1-" + std::to_string(n) + ".html'>" +
                std::to_string(n) + "</a></li>";
    }
    html += "</ul></div>";
    RoadsResult roads = RuleEngine::parseRoadsHtml(parsed.rule, html);
    EXPECT(roads.ok() && roads.roads.size() == 1);
    if (!roads.roads.empty()) {
        const auto& eps = roads.roads[0].episodes;
        EXPECT(eps.size() == 11);
        if (eps.size() == 11) {
            EXPECT(eps.front().index == 1 && eps.front().title == "1");
            EXPECT(eps.front().playUrl == "https://dm84.top/p/6290-1-1.html");
            // The fifth visible episode is episode 5, not site ordinal 7.
            EXPECT(eps[4].index == 5 && eps[4].title == "5");
            EXPECT(eps[4].playUrl == "https://dm84.top/p/6290-1-5.html");
            EXPECT(eps.back().index == 11 && eps.back().title == "11");
        }
    }

    // Non-numeric titles keep their original ordinal order.
    std::vector<EpisodeItem> specials{EpisodeItem{1, "特别篇", "u1"},
                                     EpisodeItem{2, "幕后", "u2"}};
    normalizeEpisodeOrder(specials);
    EXPECT(specials[0].index == 1 && specials[0].title == "特别篇");
    EXPECT(specials[1].index == 2 && specials[1].title == "幕后");
}

void testAnimekoDanmakuMultiSource() {
    using namespace kazumi;
    std::vector<AnimekoEpisodeRef> episodes;
    std::string err;
    const std::string subject = R"({
        "id":554779,
        "episodes":[
            {"episodeId":1738535,"sort":"1","ep":"1","type":"MAIN","name":"main1","nameCn":"正片1"},
            {"episodeId":1760223,"sort":"1","ep":"1","type":"OP","name":"op"},
            {"episodeId":1738539,"sort":"5","ep":"5","type":"MAIN","name":"main5"}
        ]})";
    EXPECT(parseAnimekoSubjectEpisodesJson(subject, episodes, &err));
    EXPECT(episodes.size() == 3);
    AnimekoEpisodeRef picked;
    EXPECT(pickAnimekoMainEpisodeId(episodes, 1, &picked) == 1738535);
    EXPECT(picked.title == "正片1");
    EXPECT(pickAnimekoMainEpisodeId(episodes, 5, &picked) == 1738539);
    EXPECT(picked.title == "main5");
    EXPECT(pickAnimekoMainEpisodeId(episodes, 2) == 0);
    // OP/ED ids must never be selected; duplicate MAIN numbers are ambiguous.
    std::vector<AnimekoEpisodeRef> dup{AnimekoEpisodeRef{1, "1", "1", "MAIN", ""},
                                       AnimekoEpisodeRef{2, "1", "1", "MAIN", ""}};
    EXPECT(pickAnimekoMainEpisodeId(dup, 1) == 0);
    // sort fallback when ep is empty.
    std::vector<AnimekoEpisodeRef> sortOnly{AnimekoEpisodeRef{77, "3", "", "MAIN", ""}};
    EXPECT(pickAnimekoMainEpisodeId(sortOnly, 3) == 77);

    const std::string pool = R"({"status":"READY","items":[
        {"id":"a","playTime":334397,"location":"NORMAL","color":16777215,"text":"挑杆了","origin":"ANIMEKO","senderId":"s"},
        {"id":"b","playTime":350,"location":"TOP","color":16646914,"text":"忍耐已经结束！","origin":"DANDANPLAY","senderId":"s"},
        {"id":"c","playTime":2000,"location":"BOTTOM","color":16711680,"text":"底部","origin":"BAHA","senderId":"s"}
    ]})";
    DanmakuResult parsed = parseAnimekoPoolJson(pool);
    EXPECT(parsed.ok() && parsed.entries.size() == 3);
    if (parsed.entries.size() == 3) {
        EXPECT(std::fabs(parsed.entries[0].time - 334.397) < 0.001);
        EXPECT(parsed.entries[0].type == 1 && parsed.entries[0].source == "animeko");
        EXPECT(parsed.entries[1].type == 5 && parsed.entries[1].source == "dandanplay");
        EXPECT(parsed.entries[1].colorRgb == 16646914u);
        EXPECT(parsed.entries[2].type == 4 && parsed.entries[2].source == "baha");
        EXPECT(parsed.entries[2].colorRgb == 0xFF0000u);
    }
    DanmakuResult pending = parseAnimekoPoolJson(R"({"status":"PENDING","items":[],"retryAfterSeconds":3})");
    EXPECT(!pending.ok() && pending.error.find("PENDING") != std::string::npos);
    EXPECT(!parseAnimekoPoolJson("not-json").ok());

    EXPECT(toSimplifiedChinese("簽簽簽！這倆也是cp嗎") == "签签签！这俩也是cp吗");
    EXPECT(toSimplifiedChinese("已经简体 abc 123") == "已经简体 abc 123");
    EXPECT(toSimplifiedChinese("") == "");

    // Real API samples containing non-BMP color emoji that the single Switch
    // CJK font cannot draw (it renders its box-with-X .notdef glyph).
    EXPECT(sanitizeDanmakuText("到此一游😁") == "到此一游");
    EXPECT(sanitizeDanmakuText("原來還沒好😂😂😂") == "原來還沒好");
    EXPECT(sanitizeDanmakuText("這麼說吧，她在日常番裡打出黑閃✋️😭🤚") ==
           "這麼說吧，她在日常番裡打出黑閃");
    EXPECT(sanitizeDanmakuText("💀💀").empty());
    EXPECT(sanitizeDanmakuText("🥚→🐣→😇") == "→→");
    EXPECT(sanitizeDanmakuText("A\u2060B\uFE0F") == "AB");
    EXPECT(sanitizeDanmakuText("普通中文 ABC 123 ± × ← → ▶ ■") ==
           "普通中文 ABC 123 ± × ← → ▶ ■");
    EXPECT(sanitizeDanmakuText("  保留 中间 空格  ").find("保留 中间 空格") == 0);

    // With the bundled Noto Emoji fallback successfully registered, emoji
    // covered by its cmap are retained (and rendered from the fallback font).
    setDanmakuEmojiFontAvailable(true);
    EXPECT(sanitizeDanmakuText("到此一游😁") == "到此一游😁");
    EXPECT(sanitizeDanmakuText("💀💀") == "💀💀");
    EXPECT(sanitizeDanmakuText("🥚→🐣→😇") == "🥚→🐣→😇");
    EXPECT(sanitizeDanmakuText("這麼說吧，她在日常番裡打出黑閃✋️😭🤚") ==
           "這麼說吧，她在日常番裡打出黑閃✋😭🤚");
    EXPECT(sanitizeDanmakuText("❤️") == "❤");
    // Newer than bundled Noto Emoji 2.001, rare CJK Ext B and unsupported
    // decorative symbols are still removed instead of becoming box-with-X.
    EXPECT(sanitizeDanmakuText("\U0001FAEA").empty());
    EXPECT(sanitizeDanmakuText("𠀀").empty());
    EXPECT(sanitizeDanmakuText("▸ ↺ ╯ □ ╯").empty());
    // The full-color atlas includes the newest real-data code point U+1FAEA
    // and all 23 distinct non-BMP characters observed in the captured pools.
    EXPECT(color_emoji::covers(0x1F601));
    EXPECT(color_emoji::covers(0x1F602));
    EXPECT(color_emoji::covers(0x1FAEA));
    EXPECT(!color_emoji::covers(0x25B8));
    EXPECT(color_emoji::indexOf(0x1F601) >= 0);
    // Text-default symbols stay text without VS16; default-emoji glyphs do not
    // need a selector. With color loaded, both Label and danmaku keep VS
    // selectors so the shared parser decides text vs emoji presentation.
    auto isTextDefault = [](uint32_t cp) {
        return std::binary_search(std::begin(color_emoji::kTextDefaultCodepoints),
                                  std::end(color_emoji::kTextDefaultCodepoints), cp);
    };
    EXPECT(isTextDefault(0x00A9));   // copyright
    EXPECT(isTextDefault(0x2764));   // heart
    EXPECT(!isTextDefault(0x1F601)); // grinning face
    EXPECT(!isTextDefault(0x270A));  // raised fist
    EXPECT(!isTextDefault(0x1FAEA)); // newest real-data emoji
    auto sequenceIndex = [](std::initializer_list<uint32_t> key) {
        size_t offset = 0;
        for (size_t i = 0; i < color_emoji::kSequenceCount; ++i) {
            const size_t len = color_emoji::kSequenceLengths[i];
            if (len == key.size() && std::equal(key.begin(), key.end(),
                                                color_emoji::kSequenceCodepoints + offset))
                return static_cast<int>(color_emoji::kSequenceAtlasIndex[i]);
            offset += len;
        }
        return -1;
    };
    EXPECT(color_emoji::kSequenceCount == 2563);
    EXPECT(color_emoji::kMaxSequenceLength == 9);
    EXPECT(sequenceIndex({0x1F44D, 0x1F3FD}) >= 1442);  // 👍🏽 new atlas cell
    EXPECT(sequenceIndex({0x1F1E8, 0x1F1F3}) >= 0);     // 🇨🇳 reuses legacy glyph cell
    EXPECT(sequenceIndex({0x1F1E8, 0x1F1F3}) < 1442);
    EXPECT(sequenceIndex({0x31, 0x20E3}) >= 0);          // keycap normalized key
    EXPECT(sequenceIndex({0x1F468, 0x200D, 0x1F469, 0x200D, 0x1F467, 0x200D, 0x1F466}) >= 1442);
    EXPECT(sequenceIndex({0x1F3F3, 0x200D, 0x1F308}) >= 1442);
    EXPECT(sequenceIndex({0x2764, 0x200D, 0x1F525}) >= 1442);
    EXPECT(sequenceIndex({0x1F3F4, 0xE0067, 0xE0062, 0xE0065, 0xE006E, 0xE0067, 0xE007F}) >= 1442);
    // 1442 single cells + 2542 new sequence glyphs = 3984 used cells; 21
    // sequence rules reuse legacy PUA cells already in the single table.
    for (uint32_t index : color_emoji::kSequenceAtlasIndex) EXPECT(index < 3984);
    setDanmakuColorEmojiAvailable(true);
    EXPECT(sanitizeDanmakuText("\U0001FAEA") == "\U0001FAEA");
    EXPECT(sanitizeDanmakuText("到此一游😁") == "到此一游😁");
    // Composite sequences survive intact even though they contain joiner,
    // selector, keycap, regional-indicator or tag code points.
    EXPECT(sanitizeDanmakuText("\U0001F44D\U0001F3FD") == "\U0001F44D\U0001F3FD");
    EXPECT(sanitizeDanmakuText("\U0001F1E8\U0001F1F3") == "\U0001F1E8\U0001F1F3");
    EXPECT(sanitizeDanmakuText("\U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466") ==
           "\U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466");
    EXPECT(sanitizeDanmakuText("\U0001F469\u200D\U0001F4BB") ==
           "\U0001F469\u200D\U0001F4BB");
    EXPECT(sanitizeDanmakuText("\U0001F3F3\uFE0F\u200D\U0001F308") ==
           "\U0001F3F3\uFE0F\u200D\U0001F308");
    EXPECT(sanitizeDanmakuText("\u2764\uFE0F\u200D\U0001F525") ==
           "\u2764\uFE0F\u200D\U0001F525");
    EXPECT(sanitizeDanmakuText("1\uFE0F\u20E3") == "1\uFE0F\u20E3");
    EXPECT(sanitizeDanmakuText("1\u20E3") == "1\u20E3");
    EXPECT(sanitizeDanmakuText("\U0001F3F4\U000E0067\U000E0062\U000E0065\U000E006E\U000E0067\U000E007F") ==
           "\U0001F3F4\U000E0067\U000E0062\U000E0065\U000E006E\U000E0067\U000E007F");
    // Presentation-aware singles: text default without VS stays ordinary,
    // VS16 selects color, VS15 keeps text, and selectors are no longer dropped.
    EXPECT(sanitizeDanmakuText("\u00A9") == "\u00A9");
    EXPECT(sanitizeDanmakuText("\u00A9\uFE0F") == "\u00A9\uFE0F");
    EXPECT(sanitizeDanmakuText("\u2764") == "\u2764");
    EXPECT(sanitizeDanmakuText("\u2764\uFE0F") == "\u2764\uFE0F");
    EXPECT(sanitizeDanmakuText("\U0001F44B\uFE0E") == "\U0001F44B\uFE0E");
    // Invalid/control characters that are not part of a recognized sequence
    // still cannot leak into the rendered text.
    EXPECT(sanitizeDanmakuText("A\u200DB\u2060C\uFE0F") == "ABC");
    setDanmakuColorEmojiAvailable(false);
    // If loading/registration fails, degrade to stripping emoji again.
    setDanmakuEmojiFontAvailable(false);
    EXPECT(sanitizeDanmakuText("到此一游😁") == "到此一游");
}

void testBundledRulesParse() {
#ifdef KAZUMINX_RULES_DIR
    namespace fs = std::filesystem;
    int ruleCount = 0;
    for (const auto& entry : fs::directory_iterator(KAZUMINX_RULES_DIR)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        if (entry.path().filename() == "index.json") continue;
        std::ifstream file(entry.path());
        std::ostringstream text;
        text << file.rdbuf();
        auto parsed = kazumi::RuleEngine::parseRuleJson(text.str());
        if (!parsed.ok()) {
            std::cerr << "[FAIL] bundled rule " << entry.path().filename().string()
                      << ": " << parsed.error << "\n";
        }
        EXPECT(parsed.ok());
        if (parsed.ok() && parsed.rule.name == "DM84") {
            EXPECT(parsed.rule.staticVideoUnsupported);
        }
        ++ruleCount;
    }
    EXPECT(ruleCount >= 14);
#endif
}

void testTitleMatching() {
    using namespace kazumi;
    BangumiItem item;
    item.id = 400602;
    item.name = "Sousou no Frieren";
    item.nameCn = "葬送的芙莉莲";

    auto exact = matchAnimeTitle(item, "葬送的芙莉莲");
    EXPECT(exact.kind == TitleMatchKind::Exact);
    EXPECT(exact.score == 100);
    EXPECT(!exact.seasonConflict);

    auto english = matchAnimeTitle(item, "Sousou no Frieren");
    EXPECT(english.kind == TitleMatchKind::Exact);
    EXPECT(english.score == 100);

    auto sequel = matchAnimeTitle(item, "葬送的芙莉莲 第二季");
    EXPECT(sequel.kind == TitleMatchKind::None);
    EXPECT(sequel.seasonConflict);

    // Full-width/CJK punctuation and Chinese season numerals normalize.
    EXPECT(normalizeTitleForMatch("Re：从零开始的异世界生活") ==
           normalizeTitleForMatch("Re:从零开始的异世界生活"));
    EXPECT(normalizeTitleForMatch("无职转生 第二季") == normalizeTitleForMatch("无职转生 第2季"));
    BangumiItem mushoku;
    mushoku.nameCn = "无职转生 第二季";
    auto sameSeason = matchAnimeTitle(mushoku, "无职转生 第2季");
    EXPECT(sameSeason.kind == TitleMatchKind::Exact);
    auto otherSeason = matchAnimeTitle(mushoku, "无职转生 第3季");
    EXPECT(otherSeason.kind == TitleMatchKind::None);
    EXPECT(otherSeason.seasonConflict);
    auto missingSeason = matchAnimeTitle(mushoku, "无职转生");
    EXPECT(missingSeason.kind == TitleMatchKind::None);
    EXPECT(missingSeason.seasonConflict);

    auto fuzzy = matchAnimeTitle(item, "葬送的芙莉莲 TV版");
    EXPECT(fuzzy.kind == TitleMatchKind::Fuzzy);
    EXPECT(fuzzy.score >= 80 && fuzzy.score < 100);
    EXPECT(!fuzzy.seasonConflict);
    auto unrelated = matchAnimeTitle(item, "坂本日常");
    EXPECT(unrelated.kind == TitleMatchKind::None);
    EXPECT(unrelated.score == 0);

    std::vector<SearchHit> hits{
        {"葬送的芙莉莲 第二季", "https://x.test/detail/1/"},
        {"葬送的芙莉莲", "https://x.test/detail/2/"},
        {"坂本日常", "https://x.test/detail/3/"},
    };
    auto choice = chooseBestHit(item, hits);
    EXPECT(choice.index == 1);
    EXPECT(choice.match.kind == TitleMatchKind::Exact);
}

void testSourceSelection() {
    using namespace kazumi;
    auto make = [](std::size_t idx, const std::string& name, const std::string& error,
                   TitleMatchKind kind, int score, bool conflict = false) {
        RuleQueryResult r;
        r.ruleIndex = idx;
        r.ruleName = name;
        r.error = error;
        r.match.kind = kind;
        r.match.score = score;
        r.match.seasonConflict = conflict;
        r.matchedTitle = "标题-" + name;
        if (error.empty()) r.roads.push_back(Road{"线路A", {}});
        return r;
    };
    std::vector<RuleQueryResult> results;
    results.push_back(make(0, "fuzzy", "", TitleMatchKind::Fuzzy, 82));
    results.push_back(make(1, "exactB", "", TitleMatchKind::Exact, 100));
    results.push_back(make(2, "failed", "网络失败", TitleMatchKind::Exact, 100));
    results.push_back(make(3, "exactA", "", TitleMatchKind::Exact, 100));
    results.push_back(make(4, "conflict", "仅找到不同季度/版本：x", TitleMatchKind::None, 0, true));

    auto ranked = rankEligibleRules(results);
    EXPECT(ranked.size() == 3);
    EXPECT(ranked[0] == 1);
    EXPECT(ranked[1] == 3);
    EXPECT(ranked[2] == 0);

    // Remembered manual source wins over a higher-scored exact source.
    EXPECT(chooseAutoSource(results, "fuzzy") == 0);
    EXPECT(chooseAutoSource(results, "exactA") == 3);
    // No preference / failed or missing preference falls back to normal rank.
    EXPECT(chooseAutoSource(results, "") == 1);
    EXPECT(chooseAutoSource(results, "failed") == 1);
    EXPECT(chooseAutoSource(results, "missing") == 1);
    std::vector<RuleQueryResult> none;
    EXPECT(chooseAutoSource(none, "") == 0);

    EXPECT(friendlySourceError("搜索失败：TCP timeout").find("超时") != std::string::npos);
    EXPECT(friendlySourceError("线路获取失败：HTTP 403").find("拒绝访问") != std::string::npos);
    EXPECT(friendlySourceError("搜索失败：SSL connect error").find("连接失败") != std::string::npos);
    EXPECT(friendlySourceError("仅找到不同季度/版本：X") == "仅找到不同季度/版本：X");
    EXPECT(friendlySourceError("该规则源需要验证码/浏览器环境，暂不支持").find("验证码") !=
           std::string::npos);
    EXPECT(friendlySourceError("raw parser stack trace").find("暂时不可用") != std::string::npos);
}

void testEpisodeFallbackPlan() {
    using namespace kazumi;
    std::vector<KazumiRule> rules(4);
    for (size_t i = 0; i < rules.size(); ++i) {
        rules[i].name = "r" + std::to_string(i);
        rules[i].baseUrl = "https://r" + std::to_string(i) + ".test";
    }
    RuleQueryResult current;
    current.ruleIndex = 0;
    current.ruleName = "r0";
    current.match.kind = TitleMatchKind::Fuzzy;
    current.match.score = 85;
    current.roads = {
        Road{"A", {EpisodeItem{1, "第1集", "https://r0.test/a/1"}, EpisodeItem{2, "第2集", "https://r0.test/a/2"}}},
        Road{"B", {EpisodeItem{1, "第1话", "https://r0.test/b/1"}, EpisodeItem{2, "第2话", "https://r0.test/b/2"}}},
    };
    RuleQueryResult fuzzy;
    fuzzy.ruleIndex = 1;
    fuzzy.ruleName = "r1";
    fuzzy.match.kind = TitleMatchKind::Fuzzy;
    fuzzy.match.score = 82;
    fuzzy.roads = {Road{"F", {EpisodeItem{1, "F1", "https://r1.test/f/1"}, EpisodeItem{2, "F2", "https://r1.test/f/2"}}}};
    RuleQueryResult exact;
    exact.ruleIndex = 2;
    exact.ruleName = "r2";
    exact.match.kind = TitleMatchKind::Exact;
    exact.match.score = 100;
    exact.roads = {
        Road{"E", {EpisodeItem{1, "E1", "https://r2.test/e/1"}, EpisodeItem{2, "E2", "https://r2.test/e/2"}}},
        Road{"E2", {EpisodeItem{2, "E2b", "https://r2.test/e2/2"}}},
    };
    RuleQueryResult failed;
    failed.ruleIndex = 3;
    failed.ruleName = "r3";
    failed.error = "网络失败";
    std::vector<RuleQueryResult> results{current, fuzzy, exact, failed};

    const EpisodeItem picked = current.roads[0].episodes[1];
    auto plan = buildEpisodeFallbackPlan(rules, results, 0, picked, 10);
    // current -> first road of each better source -> alternate current road ->
    // remaining roads. Interleaving reaches a healthy source before one CDN
    // burns the whole candidate budget.
    EXPECT(plan.size() == 5);
    EXPECT(plan[0].ruleName == "r0" && plan[0].playUrl == "https://r0.test/a/2");
    EXPECT(plan[1].ruleIndex == 2 && plan[1].playUrl == "https://r2.test/e/2");
    EXPECT(plan[2].ruleIndex == 1 && plan[2].playUrl == "https://r1.test/f/2");
    EXPECT(plan[3].ruleName == "r0" && plan[3].playUrl == "https://r0.test/b/2");
    EXPECT(plan[3].episodeTitle == "第2话");
    EXPECT(plan[4].ruleIndex == 2 && plan[4].playUrl == "https://r2.test/e2/2");

    auto capped = buildEpisodeFallbackPlan(rules, results, 0, picked, 2);
    EXPECT(capped.size() == 2);
    EXPECT(capped[0].playUrl == plan[0].playUrl);
    EXPECT(capped[1].playUrl == plan[1].playUrl);
    auto none = buildEpisodeFallbackPlan(rules, results, 0, picked, 0);
    EXPECT(none.empty());

    // Dynamic WebView-only rules (DM84 in production) stay available for
    // browsing but never auto-win or enter the static resolve plan.
    rules[2].staticVideoUnsupported = true;
    results[2].staticUnsupported = true;
    EXPECT(chooseAutoSource(results, "r2") != 2);
    auto dynamicPlan = buildEpisodeFallbackPlan(rules, results, 2, exact.roads[0].episodes[1], 24);
    EXPECT(!dynamicPlan.empty());
    for (const auto& candidate : dynamicPlan) {
        EXPECT(candidate.ruleName != "r2");
    }
    EXPECT(dynamicPlan[0].ruleName == "r0");
}

void testQueryRuleForSubject() {
    struct SubjectRuleHttp : MockHttp {
        kazumi::HttpResponse send(const kazumi::HttpRequest& req) override {
            lastUrl = req.url;
            lastMethod = req.method;
            lastBody = req.body;
            lastHeaders = req.headers;
            if (req.url.find("/search") != std::string::npos) {
                return {200,
                        R"(<div class="r"><h3><a href="/detail/1/">葬送的芙莉莲 第二季</a></h3></div>
                           <div class="r"><h3><a href="/detail/2/">葬送的芙莉莲</a></h3></div>)",
                        ""};
            }
            if (req.url.find("/detail/2/") != std::string::npos) {
                return {200, R"(<div class="eps"><a href="/play/2-1">第1集</a></div>)", ""};
            }
            return {404, "", "unexpected url"};
        }
    };
    const std::string ruleJson = R"({
        "name": "mock", "baseURL": "https://x.test",
        "searchURL": "https://x.test/search?q=@keyword",
        "searchList": "//div[@class='r']", "searchName": "//h3/a", "searchResult": "//h3/a",
        "chapterRoads": "//div[@class='eps']", "chapterResult": "//a"
    })";
    auto parsed = kazumi::RuleEngine::parseRuleJson(ruleJson);
    EXPECT(parsed.ok());
    SubjectRuleHttp http;
    kazumi::RuleEngine engine(http);
    kazumi::BangumiItem item;
    item.id = 400602;
    item.nameCn = "葬送的芙莉莲";
    auto result = kazumi::queryRuleForSubject(engine, parsed.rule, 0, item);
    EXPECT(result.ok());
    EXPECT(result.ruleName == "mock");
    EXPECT(result.matchedTitle == "葬送的芙莉莲");
    EXPECT(result.match.kind == kazumi::TitleMatchKind::Exact);
    EXPECT(result.roads.size() == 1);
    EXPECT(result.roads[0].episodes.size() == 1);
    EXPECT(result.roads[0].episodes[0].playUrl == "https://x.test/play/2-1");
    EXPECT(http.lastUrl.find("/detail/2/") != std::string::npos);
}

void testAnimekoPlaybackSources() {
    using namespace kazumi;
    // Animeko JSON-API search payloads.
    std::string error;
    const auto awHits = parseAnimekoSearchHits(AnimekoProviderKind::AniWatch,
        R"JSON({"code":0,"data":{"list":[{"id":50,"title":"葬送的芙莉莲 葬送のフリーレン (2023)"}]}})JSON", &error);
    EXPECT(error.empty() && awHits.size() == 1 && awHits[0].id == "50");
    const auto xfHits = parseAnimekoSearchHits(AnimekoProviderKind::XifanNext,
        R"([{"id":9527,"title":"葬送的芙莉莲"}])", &error);
    EXPECT(error.empty() && xfHits.size() == 1 && xfHits[0].id == "9527");
    const auto xfWrapped = parseAnimekoSearchHits(AnimekoProviderKind::XifanNext,
        R"({"data":{"items":[{"id":1,"title":"测试"}]}})", &error);
    EXPECT(error.empty() && xfWrapped.size() == 1);
    EXPECT(parseAnimekoSearchHits(AnimekoProviderKind::AniWatch, "not-json", &error).empty());
    EXPECT(!error.empty());
    // AniWatch episodes -> one road with pseudo URLs resolved on demand.
    const auto awRoads = parseAnimekoRoads(AnimekoProviderKind::AniWatch,
        R"({"code":0,"data":[{"id":641,"number":1,"title":"冒险结束 - 桜都字幕组"},{"id":642,"number":2,"title":"第二话"}]})", &error);
    EXPECT(awRoads.size() == 1 && awRoads[0].episodes.size() == 2);
    EXPECT(awRoads[0].episodes[0].index == 1 && awRoads[0].episodes[0].playUrl == "animeko://aniwatch/episode/641");
    // xifan Next grouped sources carry episode arrays per channel.
    const auto xfRoads = parseAnimekoRoads(AnimekoProviderKind::XifanNext,
        R"({"code":0,"data":{"sources":[{"name":"主线","episodes":[{"id":77,"title":"第1话","episode_number":1,"kind":"main"}]},{"name":"备用","episodes":[{"id":78,"title":"第1话 备用","episode_number":1,"kind":"main"}]}]}})", &error);
    EXPECT(error.empty() && xfRoads.size() == 2 && xfRoads[0].name == "主线");
    EXPECT(xfRoads[0].episodes[0].playUrl.find("animeko://xifan-dongman-next/episode/77") == 0);
    EXPECT(xfRoads[0].episodes[0].playUrl.find("channel=") != std::string::npos);
    // Playback responses: direct URL for AniWatch, channel candidate for xifan.
    const auto awVideo = parseAnimekoVideoResponse(AnimekoProviderKind::AniWatch,
        R"({"code":0,"data":{"id":641,"video_url":"https://backend.aniwatch.top/video.mp4"}})");
    EXPECT(awVideo.ok() && awVideo.url == "https://backend.aniwatch.top/video.mp4");
    EXPECT(!awVideo.headers.empty());
    const auto xfVideo = parseAnimekoVideoResponse(AnimekoProviderKind::XifanNext,
        R"({"candidates":[{"source_name":"A","url":"https://cdn/a.m3u8"}]})");
    EXPECT(xfVideo.ok() && xfVideo.url == "https://cdn/a.m3u8");
    // Synthetic rule identity and provider lookup.
    EXPECT(defaultAnimekoPlaySources().size() == 2);
    const auto synthetic = makeAnimekoKazumiRule(defaultAnimekoPlaySources()[1]);
    EXPECT(isAnimekoRule(synthetic));
    EXPECT(findAnimekoSource(synthetic) && findAnimekoSource(synthetic)->id == "aniwatch");
    EXPECT(!isAnimekoRule(KazumiRule{}));
    // End-to-end provider query/resolution over mocked HTTP sequence.
    struct CaptureHttp : MockHttp {
        std::vector<std::string> replies;
        size_t index = 0;
        std::vector<kazumi::HttpRequest> requests;
        kazumi::HttpResponse send(const kazumi::HttpRequest& req) override {
            requests.push_back(req);
            lastUrl = req.url;
            lastMethod = req.method;
            lastBody = req.body;
            lastHeaders = req.headers;
            std::string body = index < replies.size() ? replies[index++] : "";
            return {body.empty() ? 404 : 200, body, ""};
        }
    } http;
    http.replies = {
        R"JSON({"code":0,"data":{"list":[{"id":50,"title":"葬送的芙莉莲 葬送のフリーレン (2023)"}]}})JSON",
        R"({"code":0,"data":[{"id":641,"number":1,"title":"冒险结束"}]})",
        R"({"code":0,"data":{"id":641,"video_url":"https://backend.aniwatch.top/video.mp4"}})"};
    BangumiItem subject;
    subject.id = 400602;
    subject.name = "葬送的芙莉莲";
    subject.nameCn = "葬送的芙莉莲";
    const auto result = queryAnimekoForSubject(http, defaultAnimekoPlaySources()[1], 17, subject);
    EXPECT(result.ok() && result.ruleName == "Animeko·AniWatch");
    EXPECT(result.match.kind != TitleMatchKind::None && !result.match.seasonConflict);
    EXPECT(result.roads.size() == 1 && result.roads[0].episodes.size() == 1);
    EXPECT(http.requests.size() == 2 && http.requests[0].url.find("q=%E8%91%AC%E9%80%81") != std::string::npos);
    EXPECT(http.requests[0].headers.size() == 4);
    const auto resolved = resolveAnimekoEpisodeUrl(http, result.roads[0].episodes[0].playUrl);
    EXPECT(resolved.ok() && resolved.url == "https://backend.aniwatch.top/video.mp4");
    EXPECT(http.requests.size() == 3 && http.requests[2].url == "https://www.aniwatch.top/api/episodes/641");
    // Invalid pseudo URL must never throw or return a fake playable URL.
    EXPECT(!resolveAnimekoEpisodeUrl(http, "animeko://unknown/episode/x").ok());
}

void testLocalStore() {
    kazumi::LocalStore store("");
    kazumi::BangumiItem a;
    a.id = 400602;
    a.nameCn = "葬送的芙莉莲";
    a.ratingScore = 8.6;
    a.coverUrl = "https://lain.bgm.tv/pic/cover/c/frieren.jpg";

    EXPECT(!store.isFavorite(400602));
    EXPECT(store.toggleFavorite(a));
    EXPECT(store.isFavorite(400602));
    EXPECT(store.favorites().size() == 1);

    kazumi::HistoryEntry h;
    h.item = a;
    h.episode = 3;
    h.episodeTitle = "第03集";
    h.positionSec = 125.5;
    store.recordHistory(h);
    EXPECT(store.history().size() == 1);
    EXPECT(store.history()[0].episode == 3);

    const std::string dumped = store.toJsonString();
    kazumi::LocalStore restored("");
    EXPECT(restored.loadFromJsonString(dumped));
    EXPECT(restored.isFavorite(400602));
    EXPECT(restored.history().size() == 1);
    EXPECT(restored.history()[0].episodeTitle == "第03集");

    store.setPreferredRule(400602, "cyfz");
    EXPECT(store.preferredRule(400602) == "cyfz");
    EXPECT(store.preferredRule(1).empty());
    kazumi::LocalStore restoredPreferred("");
    EXPECT(restoredPreferred.loadFromJsonString(store.toJsonString()));
    EXPECT(restoredPreferred.preferredRule(400602) == "cyfz");
    store.setPreferredRule(400602, "");
    EXPECT(store.preferredRule(400602).empty());

    EXPECT(store.resumePosition(400602, 3) > 125.0);
    EXPECT(store.resumePosition(400602, 4) == 0.0);
    store.updateHistoryPosition(400602, 3, 200.0);
    EXPECT(store.resumePosition(400602, 3) == 200.0);
    store.updateHistoryPosition(400602, 4, 50.0);  // wrong episode: must not overwrite ep 3
    EXPECT(store.resumePosition(400602, 3) == 200.0);
    kazumi::LocalStore restoredPos("");
    EXPECT(restoredPos.loadFromJsonString(store.toJsonString()));
    EXPECT(restoredPos.resumePosition(400602, 3) == 200.0);

    // Per-card trash actions remove only their target and preserve the rest
    // of local state (other favorites, other watch entries, search history).
    kazumi::BangumiItem second;
    second.id = 511;
    second.nameCn = "第二个样本";
    EXPECT(store.toggleFavorite(second));
    kazumi::HistoryEntry secondHistory = h;
    secondHistory.item = second;
    secondHistory.episode = 1;
    secondHistory.positionSec = 88.0;
    store.recordHistory(secondHistory);
    store.addSearchHistory("保留搜索");
    EXPECT(store.removeHistory(400602));
    EXPECT(store.history().size() == 1 && store.history()[0].item.id == 511);
    EXPECT(store.resumePosition(400602, 3) == 0.0);
    EXPECT(store.resumePosition(511, 1) == 88.0);
    EXPECT(store.isFavorite(400602));
    EXPECT(store.searchHistory().size() == 1 && store.searchHistory()[0] == "保留搜索");
    EXPECT(store.removeFavorite(400602));
    EXPECT(!store.isFavorite(400602) && store.isFavorite(511));
    EXPECT(store.favorites().size() == 1 && store.favorites()[0].id == 511);
    EXPECT(!store.removeFavorite(400602));
    EXPECT(!store.removeHistory(400602));
    kazumi::LocalStore restoredRemoved("");
    EXPECT(restoredRemoved.loadFromJsonString(store.toJsonString()));
    EXPECT(restoredRemoved.history().size() == 1 &&
           restoredRemoved.history()[0].item.id == 511);
    EXPECT(restoredRemoved.resumePosition(400602, 3) == 0.0);
    EXPECT(restoredRemoved.resumePosition(511, 1) == 88.0);
    EXPECT(restoredRemoved.favorites().size() == 1 &&
           restoredRemoved.favorites()[0].id == 511);
    EXPECT(restoredRemoved.searchHistory().size() == 1 &&
           restoredRemoved.searchHistory()[0] == "保留搜索");
    store.removeFavorite(511);
    store.removeHistory(511);
    store.clearSearchHistory();

    store.addSearchHistory("芙莉莲");
    store.addSearchHistory("迷宫饭");
    store.addSearchHistory("芙莉莲");
    auto hist = store.searchHistory();
    EXPECT(hist.size() == 2);
    EXPECT(hist[0] == "芙莉莲");
    EXPECT(hist[1] == "迷宫饭");
    kazumi::LocalStore restoredSearch("");
    EXPECT(restoredSearch.loadFromJsonString(store.toJsonString()));
    EXPECT(restoredSearch.searchHistory().size() == 2);
    EXPECT(restoredSearch.searchHistory()[0] == "芙莉莲");
    store.removeSearchHistory("迷宫饭");
    EXPECT(store.searchHistory().size() == 1);
    EXPECT(store.searchHistory()[0] == "芙莉莲");
    store.clearSearchHistory();
    EXPECT(store.searchHistory().empty());

    // Bangumi token authorization persists locally; clearing removes token and
    // identity without touching favorites/history/search state.
    EXPECT(store.toggleFavorite(a));
    store.saveBangumiAuth("test-token-123", "测试账号", 424242);
    EXPECT(store.bangumiAccessToken() == "test-token-123");
    EXPECT(store.bangumiUsername() == "测试账号");
    EXPECT(store.bangumiUserId() == 424242);
    kazumi::LocalStore restoredAuth("");
    EXPECT(restoredAuth.loadFromJsonString(store.toJsonString()));
    EXPECT(restoredAuth.bangumiAccessToken() == "test-token-123");
    EXPECT(restoredAuth.bangumiUsername() == "测试账号");
    EXPECT(restoredAuth.bangumiUserId() == 424242);
    store.clearBangumiAuth();
    EXPECT(store.bangumiAccessToken().empty() && store.bangumiUserId() == 0);
    EXPECT(store.isFavorite(400602));  // authorization cleanup leaves data alone

    kazumi::PlayerPreferences prefs;
    prefs.volume = 95.0;
    prefs.muted = true;
    prefs.danmakuOpacity = 0.7;
    prefs.danmakuSpeed = 1.3;
    prefs.danmakuFontScale = 1.25;
    prefs.danmakuArea = 0.5;
    prefs.brightness = 0.8;
    prefs.danmakuSourceMode = 2;
    prefs.skipOutroSec = 30.0;
    store.savePlayerPreferences(prefs);
    kazumi::LocalStore restoredPrefs("");
    EXPECT(restoredPrefs.loadFromJsonString(store.toJsonString()));
    const auto loadedPrefs = restoredPrefs.playerPreferences();
    EXPECT(std::fabs(loadedPrefs.volume - 95.0) < 0.001);
    EXPECT(loadedPrefs.muted);
    EXPECT(std::fabs(loadedPrefs.danmakuOpacity - 0.7) < 0.001);
    EXPECT(std::fabs(loadedPrefs.danmakuSpeed - 1.3) < 0.001);
    EXPECT(std::fabs(loadedPrefs.danmakuFontScale - 1.25) < 0.001);
    EXPECT(std::fabs(loadedPrefs.danmakuArea - 0.5) < 0.001);
    EXPECT(std::fabs(loadedPrefs.brightness - 0.8) < 0.001);
    EXPECT(loadedPrefs.danmakuSourceMode == 2);
    EXPECT(std::fabs(loadedPrefs.skipOutroSec - 30.0) < 0.001);
    restoredPrefs.savePlayerPreferences(kazumi::PlayerPreferences{});
    const auto defaultPrefs = restoredPrefs.playerPreferences();
    EXPECT(std::fabs(defaultPrefs.volume - 100.0) < 0.001);
    EXPECT(!defaultPrefs.muted);
    EXPECT(std::fabs(defaultPrefs.danmakuOpacity - 1.0) < 0.001);
    EXPECT(std::fabs(defaultPrefs.danmakuSpeed - 1.0) < 0.001);
    EXPECT(std::fabs(defaultPrefs.danmakuFontScale - 1.0) < 0.001);
    EXPECT(std::fabs(defaultPrefs.danmakuArea - 0.75) < 0.001);
    EXPECT(std::fabs(defaultPrefs.brightness - 1.0) < 0.001);
    EXPECT(defaultPrefs.danmakuSourceMode == 0);
    EXPECT(std::fabs(defaultPrefs.skipOutroSec) < 0.001);

    kazumi::SearchPreferences searchPrefs;
    searchPrefs.sort = "heat";
    searchPrefs.tag = "日常";
    searchPrefs.tag2 = "原创";
    searchPrefs.minScore = 7.0;
    searchPrefs.year = 2026;
    searchPrefs.rankMax = 1000;
    searchPrefs.rankMin = 100;
    searchPrefs.weekday = 1;
    searchPrefs.weekday2 = 2;
    store.saveSearchPreferences(searchPrefs);
    kazumi::LocalStore restoredSearchPrefs("");
    EXPECT(restoredSearchPrefs.loadFromJsonString(store.toJsonString()));
    const auto loadedSearchPrefs = restoredSearchPrefs.searchPreferences();
    EXPECT(loadedSearchPrefs.sort == "heat");
    EXPECT(loadedSearchPrefs.tag == "日常");
    EXPECT(loadedSearchPrefs.tag2 == "原创");
    EXPECT(std::fabs(loadedSearchPrefs.minScore - 7.0) < 0.001);
    EXPECT(loadedSearchPrefs.year == 2026);
    EXPECT(loadedSearchPrefs.rankMax == 1000);
    EXPECT(loadedSearchPrefs.rankMin == 100);
    EXPECT(loadedSearchPrefs.weekday == 1);
    EXPECT(loadedSearchPrefs.weekday2 == 2);
    // New inclusive upper bounds and broadcast-year range round-trip.
    auto rangedPrefs = loadedSearchPrefs;
    rangedPrefs.minScore = 7.2;
    rangedPrefs.maxScore = 8.9;
    rangedPrefs.yearFrom = 2021;
    rangedPrefs.yearTo = 2024;
    rangedPrefs.rankMin = 50;
    rangedPrefs.rankMax = 2500;
    restoredSearchPrefs.saveSearchPreferences(rangedPrefs);
    const auto loadedRanged = restoredSearchPrefs.searchPreferences();
    EXPECT(std::fabs(loadedRanged.minScore - 7.2) < 0.001);
    EXPECT(std::fabs(loadedRanged.maxScore - 8.9) < 0.001);
    EXPECT(loadedRanged.yearFrom == 2021);
    EXPECT(loadedRanged.yearTo == 2024);
    EXPECT(loadedRanged.rankMin == 50);
    EXPECT(loadedRanged.rankMax == 2500);
    auto legacyPrefs = rangedPrefs;
    legacyPrefs.yearFrom = 0;
    legacyPrefs.yearTo = 0;
    legacyPrefs.year = 2023;
    restoredSearchPrefs.saveSearchPreferences(legacyPrefs);
    const auto migratedLegacy = restoredSearchPrefs.searchPreferences();
    EXPECT(migratedLegacy.yearFrom == 2023);
    EXPECT(migratedLegacy.yearTo == 2023);
    restoredSearchPrefs.saveSearchPreferences(kazumi::SearchPreferences{});
    const auto defaultSearchPrefs = restoredSearchPrefs.searchPreferences();
    EXPECT(defaultSearchPrefs.sort == "match");
    EXPECT(defaultSearchPrefs.tag.empty());
    EXPECT(defaultSearchPrefs.tag2.empty());
    EXPECT(std::fabs(defaultSearchPrefs.minScore) < 0.001);
    EXPECT(defaultSearchPrefs.year == 0);
    EXPECT(defaultSearchPrefs.rankMax == 0);
    EXPECT(defaultSearchPrefs.rankMin == 0);
    EXPECT(defaultSearchPrefs.weekday == 0);
    EXPECT(defaultSearchPrefs.weekday2 == 0);
}

void testMultiProfileStore() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "kazumi_multiprofile_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    auto writeFile = [](const fs::path& path, const std::string& text) {
        std::error_code ignore;
        if (!path.parent_path().empty()) fs::create_directories(path.parent_path(), ignore);
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        return file.good();
    };
    auto readFile = [](const fs::path& path) {
        std::ifstream file(path, std::ios::binary);
        std::ostringstream stream;
        stream << file.rdbuf();
        return stream.str();
    };

    // Profile ids become directory names. Display names are separate and are
    // limited to 64 UTF-8 code points with control characters removed.
    EXPECT(kazumi::isValidProfileId("default"));
    EXPECT(kazumi::isValidProfileId("p1760000000-2"));
    EXPECT(kazumi::isValidProfileId("A_b-9"));
    EXPECT(!kazumi::isValidProfileId(""));
    EXPECT(!kazumi::isValidProfileId("."));
    EXPECT(!kazumi::isValidProfileId(".."));
    EXPECT(!kazumi::isValidProfileId("../x"));
    EXPECT(!kazumi::isValidProfileId("a/b"));
    EXPECT(!kazumi::isValidProfileId("a\\b"));
    EXPECT(!kazumi::isValidProfileId("a b"));
    EXPECT(!kazumi::isValidProfileId(std::string(65, 'a')));
    EXPECT(kazumi::isValidProfileId(std::string(64, 'a')));
    EXPECT(kazumi::sanitizeProfileName("  档案\t\n  一  ") == "档案 一");
    EXPECT(kazumi::sanitizeProfileName(std::string("A\0B", 3)) == "AB");
    EXPECT(kazumi::sanitizeProfileName("   ").empty());
    std::string seventyChars;
    std::string sixtyFourChars;
    for (int i = 0; i < 70; ++i) seventyChars += "字";
    for (int i = 0; i < 64; ++i) sixtyFourChars += "字";
    EXPECT(kazumi::sanitizeProfileName(seventyChars) == sixtyFourChars);

    // Legacy store.json migration: every old account/user and global field
    // must survive the split, and the old file must remain intact with a
    // byte-for-byte backup until the new index commits.
    {
        const fs::path base = root / "legacy";
        fs::create_directories(base);
        const fs::path storePath = base / "store.json";
        const std::string legacyText = R"json({
  "favorites": [
    {"id": 400602, "name": "Frieren", "nameCn": "葬送的芙莉莲", "airDate": "2023-09-29", "rank": 1, "ratingScore": 9.3, "coverUrl": "https://lain.bgm.tv/a.jpg"},
    {"id": 400603, "name": "Dungeon Meshi", "nameCn": "迷宫饭", "airDate": "2024-01-04", "rank": 2, "ratingScore": 8.9, "coverUrl": "https://lain.bgm.tv/b.jpg"}
  ],
  "favoriteStatus": {"400602": 3, "400603": 2},
  "favoriteUpdatedAt": {"400602": 1700000101, "400603": 1700000102},
  "favoriteRemovedAt": {"400603": 1700000103},
  "history": [
    {"item": {"id": 400602, "name": "Frieren", "nameCn": "葬送的芙莉莲", "airDate": "2023-09-29", "rank": 1, "ratingScore": 9.3, "coverUrl": "https://lain.bgm.tv/a.jpg"}, "episode": 5, "episodeTitle": "第05集", "positionSec": 321.5}
  ],
  "preferredRules": {"400602": "ruleA"},
  "searchHistory": ["frieren", "芙莉莲"],
  "playerPrefs": {"volume": 42.5, "muted": true, "danmakuOpacity": 0.7, "danmakuSpeed": 1.3, "danmakuFontScale": 1.25, "danmakuArea": 0.5, "brightness": 0.8, "danmakuSourceMode": 2, "skipOutroSec": 30.0},
  "searchPrefs": {"sort": "heat", "tag": "日常", "tag2": "原创", "minScore": 7.0, "maxScore": 9.0, "year": 0, "yearFrom": 2021, "yearTo": 2024, "rankMax": 2500, "rankMin": 50, "weekday": 1, "weekday2": 2},
  "coverCacheMb": 100,
  "uiLanguage": "en",
  "englishTitles": {"400602": "Frieren: Beyond Journey's End"},
  "bangumiToken": "legacy-token-A",
  "bangumiUsername": "legacy_alice",
  "bangumiUserId": 12345
})json";
        EXPECT(writeFile(storePath, legacyText));

        kazumi::LocalStore migrated(storePath.string());
        EXPECT(migrated.loadSettings());
        EXPECT(fs::exists(base / "settings.json"));
        EXPECT(fs::exists(base / "profiles.json"));
        EXPECT(fs::exists(base / "profiles/default/store.json"));
        EXPECT(fs::exists(base / "store.json"));
        EXPECT(fs::exists(base / "store.json.bak"));
        EXPECT(readFile(base / "store.json") == legacyText);
        EXPECT(readFile(base / "store.json.bak") == legacyText);
        EXPECT(migrated.profiles().size() == 1);
        EXPECT(migrated.lastUsedProfileId() == "default");
        EXPECT(migrated.currentProfileId().empty());

        const std::string settingsText = readFile(base / "settings.json");
        const std::string profileText = readFile(base / "profiles/default/store.json");
        EXPECT(settingsText.find("\"playerPrefs\"") != std::string::npos);
        EXPECT(settingsText.find("\"searchPrefs\"") != std::string::npos);
        EXPECT(settingsText.find("bangumiToken") == std::string::npos);
        EXPECT(settingsText.find("searchHistory") == std::string::npos);
        EXPECT(profileText.find("bangumiToken") != std::string::npos);
        EXPECT(profileText.find("playerPrefs") == std::string::npos);
        EXPECT(profileText.find("uiLanguage") == std::string::npos);

        EXPECT(migrated.loadProfile("default"));
        EXPECT(migrated.currentProfileId() == "default");
        EXPECT(migrated.favorites().size() == 2);
        EXPECT(migrated.favoriteStatus(400602) == 3);
        EXPECT(migrated.favoriteUpdatedAt(400602) == 1700000101LL);
        EXPECT(migrated.favoriteRemovedAt(400603) == 1700000103LL);
        EXPECT(migrated.history().size() == 1);
        EXPECT(migrated.history()[0].episode == 5);
        EXPECT(migrated.history()[0].positionSec > 321.4 &&
               migrated.history()[0].positionSec < 321.6);
        EXPECT(migrated.preferredRule(400602) == "ruleA");
        EXPECT(migrated.searchHistory().size() == 2);
        EXPECT(migrated.searchHistory()[0] == "frieren");
        EXPECT(migrated.bangumiAccessToken() == "legacy-token-A");
        EXPECT(migrated.bangumiUsername() == "legacy_alice");
        EXPECT(migrated.bangumiUserId() == 12345);
        EXPECT(migrated.playerPreferences().volume > 42.4 &&
               migrated.playerPreferences().volume < 42.6);
        EXPECT(migrated.playerPreferences().muted);
        EXPECT(migrated.playerPreferences().danmakuSpeed > 1.29 &&
               migrated.playerPreferences().danmakuSpeed < 1.31);
        EXPECT(migrated.playerPreferences().danmakuSourceMode == 2);
        EXPECT(migrated.playerPreferences().skipOutroSec > 29.9 &&
               migrated.playerPreferences().skipOutroSec < 30.1);
        EXPECT(migrated.searchPreferences().sort == "heat");
        EXPECT(migrated.searchPreferences().tag == "日常");
        EXPECT(migrated.searchPreferences().tag2 == "原创");
        EXPECT(migrated.searchPreferences().minScore > 6.99 &&
               migrated.searchPreferences().minScore < 7.01);
        EXPECT(migrated.searchPreferences().maxScore > 8.99 &&
               migrated.searchPreferences().maxScore < 9.01);
        EXPECT(migrated.searchPreferences().yearFrom == 2021);
        EXPECT(migrated.searchPreferences().yearTo == 2024);
        EXPECT(migrated.searchPreferences().rankMin == 50);
        EXPECT(migrated.searchPreferences().rankMax == 2500);
        EXPECT(migrated.searchPreferences().weekday == 1);
        EXPECT(migrated.searchPreferences().weekday2 == 2);
        EXPECT(migrated.coverCacheSizeMb() == 100);
        EXPECT(migrated.uiLanguageCode() == "en");
        EXPECT(migrated.englishTitle(400602) == "Frieren: Beyond Journey's End");
        EXPECT(migrated.startupNotices().empty());

        // A second write to the new profile store must win over the legacy
        // file. Once profiles.json exists, store.json is never consulted.
        migrated.saveBangumiAuth("fresh-token-A", "fresh_alice", 12345);
        EXPECT(writeFile(storePath,
                         R"json({"bangumiToken":"stale-legacy-token","bangumiUsername":"stale_legacy_user"})json"));
        kazumi::LocalStore reloaded(storePath.string());
        EXPECT(reloaded.loadSettings());
        const auto summaries = reloaded.profileSummaries();
        EXPECT(summaries.size() == 1 && summaries[0].dataOk && summaries[0].signedIn);
        EXPECT(summaries[0].bangumiUsername == "fresh_alice");
        EXPECT(summaries[0].bangumiUserId == 12345);
        EXPECT(reloaded.loadProfile("default"));
        EXPECT(reloaded.bangumiAccessToken() == "fresh-token-A");
        EXPECT(reloaded.bangumiUsername() == "fresh_alice");
        EXPECT(reloaded.favorites().size() == 2);
        EXPECT(reloaded.searchHistory().size() == 2);
    }

    // profiles.json is the commit marker. If a migration is interrupted after
    // some new files were written, the legacy file remains authoritative and
    // the split is completed again; partial new files must not hide global
    // settings or account data from the old store.
    {
        const fs::path base = root / "partial_legacy";
        fs::create_directories(base / "profiles/default");
        const std::string legacyText = R"json({
  "bangumiToken": "legacy-authoritative",
  "bangumiUsername": "legacy_user",
  "bangumiUserId": 77,
  "favorites": [{"id": 501, "name": "Partial", "nameCn": "部分迁移", "airDate": "2024-01-01", "rank": 1, "ratingScore": 8.0, "coverUrl": "https://lain.bgm.tv/p.jpg"}],
  "history": [{"item": {"id": 501, "name": "Partial", "nameCn": "部分迁移", "airDate": "2024-01-01", "rank": 1, "ratingScore": 8.0, "coverUrl": "https://lain.bgm.tv/p.jpg"}, "episode": 3, "episodeTitle": "第03集", "positionSec": 44.0}],
  "searchHistory": ["legacy-search"],
  "playerPrefs": {"volume": 70.0, "muted": true, "danmakuSpeed": 1.2},
  "searchPrefs": {"sort": "heat", "tag": "日常"},
  "coverCacheMb": 100,
  "uiLanguage": "en",
  "englishTitles": {"501": "Partial English"}
})json";
        const std::string partialProfile =
            R"json({"bangumiToken":"uncommitted-new-token","bangumiUsername":"uncommitted","favorites":[],"history":[],"searchHistory":[]})json";
        const std::string partialSettings =
            R"json({"playerPrefs":{"volume":10.0},"searchPrefs":{},"coverCacheMb":50,"uiLanguage":"zh-Hans","englishTitles":{}})json";
        EXPECT(writeFile(base / "store.json", legacyText));
        EXPECT(writeFile(base / "profiles/default/store.json", partialProfile));
        EXPECT(writeFile(base / "settings.json", partialSettings));
        EXPECT(!fs::exists(base / "profiles.json"));

        kazumi::LocalStore completed((base / "store.json").string());
        EXPECT(completed.loadSettings());
        EXPECT(fs::exists(base / "profiles.json"));
        EXPECT(fs::exists(base / "store.json.bak"));
        EXPECT(readFile(base / "store.json") == legacyText);
        EXPECT(completed.playerPreferences().volume > 69.9 &&
               completed.playerPreferences().volume < 70.1);
        EXPECT(completed.playerPreferences().muted);
        EXPECT(completed.coverCacheSizeMb() == 100);
        EXPECT(completed.uiLanguageCode() == "en");
        EXPECT(completed.englishTitle(501) == "Partial English");
        EXPECT(completed.startupNotices().empty());
        EXPECT(completed.loadProfile("default"));
        EXPECT(completed.bangumiAccessToken() == "legacy-authoritative");
        EXPECT(completed.bangumiUsername() == "legacy_user");
        EXPECT(completed.favorites().size() == 1 && completed.favorites()[0].id == 501);
        EXPECT(completed.history().size() == 1 && completed.history()[0].item.id == 501);
        EXPECT(completed.searchHistory().size() == 1 &&
               completed.searchHistory()[0] == "legacy-search");
    }

    // Profile A and B own separate auth, favorites, history and search data.
    // Device-wide preferences stay shared in both directions. A logout and a
    // later re-login touch only A's auth fields.
    {
        const fs::path base = root / "isolation";
        fs::create_directories(base);
        kazumi::LocalStore store((base / "store.json").string());
        EXPECT(store.loadSettings());
        EXPECT(store.profiles().size() == 1);
        EXPECT(store.lastUsedProfileId() == "default");
        EXPECT(store.suggestProfileName() == kazumi::uiFormat("档案 {0}", {"2"}));
        EXPECT(store.loadProfile("default"));

        std::string idB;
        std::string error;
        EXPECT(store.createProfile("档案 B", &idB, &error));
        EXPECT(kazumi::isValidProfileId(idB));
        EXPECT(store.profiles().size() == 2);

        kazumi::BangumiItem itemA;
        itemA.id = 101;
        itemA.nameCn = "A 的番剧";
        EXPECT(store.toggleFavorite(itemA));
        EXPECT(store.setFavoriteStatus(101, 3, 1700000201LL));
        kazumi::BangumiItem removedA;
        removedA.id = 102;
        removedA.nameCn = "A 取消的番剧";
        EXPECT(store.toggleFavorite(removedA));
        EXPECT(store.removeFavorite(102));
        const long long tombstoneA = store.favoriteRemovedAt(102);
        EXPECT(tombstoneA > 0);
        kazumi::HistoryEntry historyA;
        historyA.item = itemA;
        historyA.episode = 4;
        historyA.episodeTitle = "第04集";
        historyA.positionSec = 88.25;
        store.recordHistory(historyA);
        store.setPreferredRule(101, "ruleA");
        store.addSearchHistory("alpha");
        store.saveBangumiAuth("token-a-101", "alice", 1001);

        EXPECT(store.activateProfile(idB));
        EXPECT(store.currentProfileId() == idB);
        EXPECT(store.bangumiAccessToken().empty());
        EXPECT(store.bangumiUsername().empty());
        EXPECT(store.bangumiUserId() == 0);
        EXPECT(store.favorites().empty());
        EXPECT(store.history().empty());
        EXPECT(store.preferredRule(101).empty());
        EXPECT(store.searchHistory().empty());
        EXPECT(store.favoriteRemovedAt(102) == 0);

        kazumi::BangumiItem itemB;
        itemB.id = 202;
        itemB.nameCn = "B 的番剧";
        EXPECT(store.toggleFavorite(itemB));
        EXPECT(store.setFavoriteStatus(202, 1, 1700000301LL));
        kazumi::HistoryEntry historyB;
        historyB.item = itemB;
        historyB.episode = 2;
        historyB.positionSec = 12.5;
        store.recordHistory(historyB);
        store.setPreferredRule(202, "ruleB");
        store.addSearchHistory("beta");
        store.saveBangumiAuth("token-b-202", "bob", 2002);

        const auto twoProfiles = store.profileSummaries();
        EXPECT(twoProfiles.size() == 2);
        bool sawProfileA = false;
        bool sawProfileB = false;
        for (const auto& summary : twoProfiles) {
            if (summary.profile.id == "default") {
                sawProfileA = summary.dataOk && summary.signedIn &&
                              summary.bangumiUserId == 1001 &&
                              summary.bangumiUsername == "alice";
            } else if (summary.profile.id == idB) {
                sawProfileB = summary.dataOk && summary.signedIn &&
                              summary.bangumiUserId == 2002 &&
                              summary.bangumiUsername == "bob";
            }
        }
        EXPECT(sawProfileA && sawProfileB);

        EXPECT(store.activateProfile("default"));
        EXPECT(store.favorites().size() == 1 && store.favorites()[0].id == 101);
        EXPECT(store.favoriteStatus(101) == 3);
        EXPECT(store.favoriteUpdatedAt(101) == 1700000201LL);
        EXPECT(store.favoriteRemovedAt(102) == tombstoneA);
        EXPECT(store.history().size() == 1 && store.history()[0].item.id == 101);
        EXPECT(store.history()[0].positionSec > 88.24 &&
               store.history()[0].positionSec < 88.26);
        EXPECT(store.preferredRule(101) == "ruleA");
        EXPECT(store.searchHistory().size() == 1 && store.searchHistory()[0] == "alpha");
        EXPECT(store.bangumiAccessToken() == "token-a-101");
        EXPECT(store.bangumiUsername() == "alice");
        EXPECT(store.bangumiUserId() == 1001);

        store.clearBangumiAuth();
        EXPECT(store.bangumiAccessToken().empty());
        EXPECT(store.bangumiUsername().empty());
        EXPECT(store.bangumiUserId() == 0);
        EXPECT(store.favorites().size() == 1);
        EXPECT(store.history().size() == 1);
        EXPECT(store.searchHistory().size() == 1);
        EXPECT(store.activateProfile(idB));
        EXPECT(store.bangumiAccessToken() == "token-b-202");
        EXPECT(store.bangumiUsername() == "bob");
        EXPECT(store.favorites().size() == 1 && store.favorites()[0].id == 202);
        EXPECT(store.history().size() == 1 && store.history()[0].item.id == 202);
        EXPECT(store.searchHistory().size() == 1 && store.searchHistory()[0] == "beta");
        EXPECT(store.activateProfile("default"));
        store.saveBangumiAuth("token-a-relogin", "alice2", 1002);
        EXPECT(store.bangumiAccessToken() == "token-a-relogin");
        EXPECT(store.activateProfile(idB));
        EXPECT(store.bangumiAccessToken() == "token-b-202");
        EXPECT(store.bangumiUsername() == "bob");
        EXPECT(store.searchHistory().size() == 1 && store.searchHistory()[0] == "beta");

        // Shared settings changed in either profile remain visible in the
        // other and are saved to settings.json, not to a profile file.
        EXPECT(store.activateProfile("default"));
        kazumi::PlayerPreferences prefs;
        prefs.volume = 37.0;
        prefs.muted = true;
        prefs.danmakuSpeed = 1.4;
        prefs.danmakuSourceMode = 2;
        store.savePlayerPreferences(prefs);
        kazumi::SearchPreferences searchPrefs;
        searchPrefs.sort = "rank";
        searchPrefs.tag = "日常";
        searchPrefs.tag2 = "原创";
        searchPrefs.minScore = 7.0;
        searchPrefs.maxScore = 9.0;
        searchPrefs.yearFrom = 2020;
        searchPrefs.yearTo = 2025;
        searchPrefs.rankMin = 10;
        searchPrefs.rankMax = 1000;
        searchPrefs.weekday = 3;
        searchPrefs.weekday2 = 4;
        store.saveSearchPreferences(searchPrefs);
        store.setCoverCacheSizeMb(100);
        store.setUiLanguageCode("en");
        store.setEnglishTitle(101, "Shared English Title");

        EXPECT(store.activateProfile(idB));
        EXPECT(store.playerPreferences().volume > 36.9 &&
               store.playerPreferences().volume < 37.1);
        EXPECT(store.playerPreferences().muted);
        EXPECT(store.playerPreferences().danmakuSpeed > 1.39 &&
               store.playerPreferences().danmakuSpeed < 1.41);
        EXPECT(store.playerPreferences().danmakuSourceMode == 2);
        EXPECT(store.searchPreferences().sort == "rank");
        EXPECT(store.searchPreferences().tag == "日常");
        EXPECT(store.searchPreferences().tag2 == "原创");
        EXPECT(store.searchPreferences().minScore > 6.99 &&
               store.searchPreferences().minScore < 7.01);
        EXPECT(store.searchPreferences().maxScore > 8.99 &&
               store.searchPreferences().maxScore < 9.01);
        EXPECT(store.searchPreferences().yearFrom == 2020);
        EXPECT(store.searchPreferences().yearTo == 2025);
        EXPECT(store.searchPreferences().rankMin == 10);
        EXPECT(store.searchPreferences().rankMax == 1000);
        EXPECT(store.searchPreferences().weekday == 3);
        EXPECT(store.searchPreferences().weekday2 == 4);
        EXPECT(store.coverCacheSizeMb() == 100);
        EXPECT(store.uiLanguageCode() == "en");
        EXPECT(store.englishTitle(101) == "Shared English Title");
        EXPECT(store.bangumiAccessToken() == "token-b-202");

        prefs.volume = 12.0;
        prefs.muted = false;
        store.savePlayerPreferences(prefs);
        searchPrefs.sort = "score";
        searchPrefs.tag.clear();
        store.saveSearchPreferences(searchPrefs);
        store.setCoverCacheSizeMb(20);
        store.setUiLanguageCode("zh-Hant");
        store.setEnglishTitle(101, "Changed in B");
        EXPECT(store.activateProfile("default"));
        EXPECT(store.playerPreferences().volume > 11.9 &&
               store.playerPreferences().volume < 12.1);
        EXPECT(!store.playerPreferences().muted);
        EXPECT(store.searchPreferences().sort == "score");
        EXPECT(store.searchPreferences().tag.empty());
        EXPECT(store.coverCacheSizeMb() == 20);
        EXPECT(store.uiLanguageCode() == "zh-Hant");
        EXPECT(store.englishTitle(101) == "Changed in B");
        EXPECT(store.bangumiAccessToken() == "token-a-relogin");
        EXPECT(store.searchHistory().size() == 1 && store.searchHistory()[0] == "alpha");

        const std::string settingsText = readFile(base / "settings.json");
        EXPECT(settingsText.find("playerPrefs") != std::string::npos);
        EXPECT(settingsText.find("token-a") == std::string::npos);
        EXPECT(settingsText.find("token-b") == std::string::npos);
        EXPECT(settingsText.find("searchHistory") == std::string::npos);
        for (const auto& entry : store.profiles()) {
            const std::string text = readFile(base / "profiles" / entry.id / "store.json");
            EXPECT(text.find("playerPrefs") == std::string::npos);
            EXPECT(text.find("searchPrefs") == std::string::npos);
            EXPECT(text.find("englishTitles") == std::string::npos);
            EXPECT(text.find("\"uiLanguage\"") == std::string::npos);
        }

        kazumi::LocalStore reloaded((base / "store.json").string());
        EXPECT(reloaded.loadSettings());
        EXPECT(reloaded.coverCacheSizeMb() == 20);
        EXPECT(reloaded.uiLanguageCode() == "zh-Hant");
        EXPECT(reloaded.searchPreferences().sort == "score");
        EXPECT(reloaded.englishTitle(101) == "Changed in B");
        EXPECT(reloaded.loadProfile("default"));
        EXPECT(reloaded.bangumiAccessToken() == "token-a-relogin");
        EXPECT(reloaded.favorites().size() == 1 && reloaded.favorites()[0].id == 101);
        EXPECT(reloaded.favoriteRemovedAt(102) == tombstoneA);
        EXPECT(reloaded.history().size() == 1 && reloaded.history()[0].item.id == 101);
        EXPECT(reloaded.searchHistory().size() == 1 && reloaded.searchHistory()[0] == "alpha");
        EXPECT(reloaded.loadProfile(idB));
        EXPECT(reloaded.bangumiAccessToken() == "token-b-202");
        EXPECT(reloaded.bangumiUsername() == "bob");
        EXPECT(reloaded.favorites().size() == 1 && reloaded.favorites()[0].id == 202);
        EXPECT(reloaded.history().size() == 1 && reloaded.history()[0].item.id == 202);
        EXPECT(reloaded.searchHistory().size() == 1 && reloaded.searchHistory()[0] == "beta");
    }

    // Rename/delete rules, generated ids and the last-profile guard.
    {
        const fs::path base = root / "operations";
        fs::create_directories(base);
        kazumi::LocalStore store((base / "store.json").string());
        EXPECT(store.loadSettings());
        EXPECT(store.loadProfile("default"));
        store.saveBangumiAuth("token-a-ops", "alice", 1);
        std::string idB;
        std::string idC;
        std::string error;
        EXPECT(store.createProfile("  第二   档案\t ", &idB, &error));
        EXPECT(store.createProfile("档案 C", &idC, &error));
        EXPECT(store.profiles().size() == 3);
        EXPECT(!idB.empty() && !idC.empty() && idB != idC && idB != "default");
        EXPECT(fs::exists(base / "profiles" / idB / "store.json"));
        EXPECT(!store.createProfile("   ", nullptr, &error));
        EXPECT(!error.empty());

        auto findName = [&store](const std::string& id) {
            for (const auto& entry : store.profiles()) {
                if (entry.id == id) return entry.name;
            }
            return std::string();
        };
        EXPECT(findName(idB) == "第二 档案");
        EXPECT(store.renameProfile(idB, "新 名字", &error));
        EXPECT(findName(idB) == "新 名字");
        EXPECT(!store.renameProfile(idB, "   ", &error));
        EXPECT(!error.empty());
        EXPECT(!store.renameProfile("missing-id", "X", &error));
        EXPECT(store.setLastUsedProfile(idB));
        EXPECT(store.lastUsedProfileId() == idB);
        EXPECT(store.canDeleteProfile(idB));
        EXPECT(store.deleteProfile(idB, &error));
        EXPECT(store.profiles().size() == 2);
        EXPECT(findName(idB).empty());
        EXPECT(!fs::exists(base / "profiles" / idB));
        EXPECT(store.lastUsedProfileId() == "default");

        EXPECT(store.setLastUsedProfile(idC));
        EXPECT(store.deleteProfile(idC, &error));
        EXPECT(store.profiles().size() == 1);
        EXPECT(store.lastUsedProfileId() == "default");
        EXPECT(!store.canDeleteProfile("default"));
        EXPECT(!store.deleteProfile("default", &error));
        EXPECT(!error.empty());
        EXPECT(store.profiles().size() == 1);
        EXPECT(fs::exists(base / "profiles/default/store.json"));
        EXPECT(!store.deleteProfile("missing-id", &error));
        EXPECT(!store.canDeleteProfile("missing-id"));

        EXPECT(store.loadProfile("default"));
        EXPECT(store.bangumiAccessToken() == "token-a-ops");
        EXPECT(store.favorites().empty());
    }

    // Corrupt, missing and type-mismatched profile files fall back to an
    // empty profile without touching the other profiles, and keep a backup.
    {
        const fs::path base = root / "corrupt_profile";
        fs::create_directories(base);
        kazumi::LocalStore store((base / "store.json").string());
        EXPECT(store.loadSettings());
        EXPECT(store.loadProfile("default"));
        store.saveBangumiAuth("token-a-ok", "alice", 1);
        kazumi::BangumiItem item;
        item.id = 303;
        item.nameCn = "A 保留的收藏";
        EXPECT(store.toggleFavorite(item));
        std::string idB;
        std::string idC;
        std::string idD;
        std::string error;
        EXPECT(store.createProfile("Damaged", &idB, &error));
        EXPECT(store.createProfile("Missing", &idC, &error));
        EXPECT(store.createProfile("WrongTypes", &idD, &error));
        EXPECT(store.activateProfile(idB));
        store.saveBangumiAuth("token-b-damaged", "bob", 2);
        store.addSearchHistory("b");
        EXPECT(store.activateProfile(idC));
        store.saveBangumiAuth("token-c-missing", "carol", 3);
        store.addSearchHistory("c");

        const fs::path pathB = base / "profiles" / idB / "store.json";
        const fs::path pathC = base / "profiles" / idC / "store.json";
        const fs::path pathD = base / "profiles" / idD / "store.json";
        const std::string broken = "{ this is not json";
        const std::string wrongTypes = R"json({"bangumiToken":123,"bangumiUsername":false,"favorites":"not-an-array","history":42,"searchHistory":{},"preferredRules":[]})json";
        EXPECT(writeFile(pathB, broken));
        EXPECT(writeFile(pathD, wrongTypes));
        EXPECT(fs::remove(pathC));

        kazumi::LocalStore boot((base / "store.json").string());
        EXPECT(boot.loadSettings());
        auto summaries = boot.profileSummaries();
        EXPECT(summaries.size() == 4);
        for (const auto& summary : summaries) {
            if (summary.profile.id == "default") {
                EXPECT(summary.dataOk && summary.signedIn);
                EXPECT(summary.bangumiUsername == "alice");
                EXPECT(summary.bangumiUserId == 1);
            } else if (summary.profile.id == idB || summary.profile.id == idC ||
                       summary.profile.id == idD) {
                EXPECT(!summary.dataOk);
                EXPECT(!summary.signedIn);
            }
        }

        EXPECT(boot.loadProfile(idB));
        EXPECT(boot.startupNotices().size() == 1);
        EXPECT(boot.startupNotices()[0] == "档案数据损坏，已保留备份并使用空档案");
        EXPECT(boot.bangumiAccessToken().empty());
        EXPECT(boot.favorites().empty());
        EXPECT(boot.searchHistory().empty());
        EXPECT(fs::exists(base / "profiles" / idB / "store.json.bak"));
        EXPECT(readFile(base / "profiles" / idB / "store.json.bak") == broken);

        boot.clearStartupNotices();
        EXPECT(boot.loadProfile(idC));
        EXPECT(boot.startupNotices().size() == 1);
        EXPECT(boot.startupNotices()[0] == "档案数据缺失，已使用空档案");
        EXPECT(boot.bangumiAccessToken().empty());
        EXPECT(boot.searchHistory().empty());

        boot.clearStartupNotices();
        EXPECT(boot.loadProfile(idD));
        EXPECT(boot.startupNotices().size() == 1);
        EXPECT(boot.startupNotices()[0] == "档案数据损坏，已保留备份并使用空档案");
        EXPECT(boot.bangumiAccessToken().empty());
        EXPECT(boot.favorites().empty());
        EXPECT(boot.preferredRule(303).empty());
        EXPECT(fs::exists(base / "profiles" / idD / "store.json.bak"));
        EXPECT(readFile(base / "profiles" / idD / "store.json.bak") == wrongTypes);

        EXPECT(boot.loadProfile("default"));
        EXPECT(boot.bangumiAccessToken() == "token-a-ok");
        EXPECT(boot.favorites().size() == 1 && boot.favorites()[0].id == 303);
    }

    // A damaged settings file is backed up separately and only resets global
    // defaults; account data in the active profile remains intact.
    {
        const fs::path base = root / "corrupt_settings";
        fs::create_directories(base);
        kazumi::LocalStore store((base / "store.json").string());
        EXPECT(store.loadSettings());
        EXPECT(store.loadProfile("default"));
        store.saveBangumiAuth("token-survives-settings", "alice", 1);
        store.setCoverCacheSizeMb(100);
        store.setUiLanguageCode("en");
        const std::string badSettings =
            R"json({"playerPrefs":[],"searchPrefs":"bad","coverCacheMb":"lots","uiLanguage":123,"englishTitles":[]})json";
        EXPECT(writeFile(base / "settings.json", badSettings));

        kazumi::LocalStore boot((base / "store.json").string());
        EXPECT(boot.loadSettings());
        EXPECT(boot.startupNotices().size() == 1);
        EXPECT(boot.startupNotices()[0] == "全局设置损坏，已保留备份并使用默认设置");
        EXPECT(fs::exists(base / "settings.json.bak"));
        EXPECT(readFile(base / "settings.json.bak") == badSettings);
        EXPECT(boot.coverCacheSizeMb() == 50);
        EXPECT(boot.uiLanguageCode() == "zh-Hans");
        EXPECT(boot.englishTitle(303).empty());
        EXPECT(boot.loadProfile("default"));
        EXPECT(boot.bangumiAccessToken() == "token-survives-settings");
    }

    // A damaged profiles.json is backed up and the list is rebuilt from the
    // safe profile directories. The old single-file store stays ignored.
    {
        const fs::path base = root / "corrupt_index";
        fs::create_directories(base);
        kazumi::LocalStore store((base / "store.json").string());
        EXPECT(store.loadSettings());
        EXPECT(store.loadProfile("default"));
        store.saveBangumiAuth("token-a-index", "alice", 1);
        store.setUiLanguageCode("zh-Hant");
        std::string idB;
        std::string error;
        EXPECT(store.createProfile("Second", &idB, &error));
        EXPECT(store.activateProfile(idB));
        store.saveBangumiAuth("token-b-index", "bob", 2);

        const std::string badIndex = "{ broken index";
        EXPECT(writeFile(base / "profiles.json", badIndex));
        kazumi::LocalStore boot((base / "store.json").string());
        EXPECT(boot.loadSettings());
        EXPECT(boot.startupNotices().size() == 1);
        EXPECT(boot.startupNotices()[0] == "档案索引损坏，已保留备份并重建档案列表");
        EXPECT(fs::exists(base / "profiles.json.bak"));
        EXPECT(readFile(base / "profiles.json.bak") == badIndex);
        EXPECT(boot.profiles().size() == 2);
        EXPECT(!boot.lastUsedProfileId().empty());
        EXPECT(boot.uiLanguageCode() == "zh-Hant");
        EXPECT(boot.loadProfile("default"));
        EXPECT(boot.bangumiAccessToken() == "token-a-index");
        EXPECT(boot.loadProfile(idB));
        EXPECT(boot.bangumiAccessToken() == "token-b-index");
    }

    fs::remove_all(root, ec);
}

void testSystemAccountProfiles() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "kazumi_system_profile_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const std::string uidA = "nx-0123456789abcdef0123456789abcdef";
    const std::string uidB = "nx-fedcba9876543210fedcba9876543210";

    {
        const fs::path base = root / "accounts";
        fs::create_directories(base, ec);
        kazumi::LocalStore store((base / "store.json").string());
        store.loadSettings();
        EXPECT(store.profiles().size() == 1);
        EXPECT(store.activateSystemProfile(uidA, "Alice"));
        EXPECT(store.currentProfileId() == uidA);
        EXPECT(store.bangumiAccessToken().empty());
        store.saveBangumiAuth("token-account-a", "Alice", 11);
        EXPECT(store.activateSystemProfile(uidB, "Bob"));
        EXPECT(store.currentProfileId() == uidB);
        EXPECT(store.bangumiAccessToken().empty());
        store.saveBangumiAuth("token-account-b", "Bob", 22);
        EXPECT(store.profiles().size() == 3);

        // The system nickname is the display name of that account's profile.
        EXPECT(store.activateSystemProfile(uidA, "Alice Renamed"));
        bool nameSynced = false;
        for (const auto& entry : store.profiles()) {
            if (entry.id == uidA) nameSynced = entry.name == "Alice Renamed";
        }
        EXPECT(nameSynced);
        EXPECT(store.bangumiAccessToken() == "token-account-a");
        EXPECT(store.bangumiUsername() == "Alice");

        kazumi::LocalStore reloaded((base / "store.json").string());
        reloaded.loadSettings();
        EXPECT(reloaded.lastUsedProfileId() == uidA);
        EXPECT(reloaded.loadProfile(uidA));
        EXPECT(reloaded.bangumiAccessToken() == "token-account-a");
        EXPECT(reloaded.bangumiUserId() == 11);
        EXPECT(reloaded.loadProfile(uidB));
        EXPECT(reloaded.bangumiAccessToken() == "token-account-b");
        EXPECT(reloaded.bangumiUserId() == 22);
    }

    {
        // A single pre-Switch-account profile is adopted by the chosen system
        // account (move, not copy), so its login/favorites are not duplicated
        // into another account. A second account starts fresh.
        const fs::path base = root / "legacy-move";
        fs::create_directories(base, ec);
        kazumi::LocalStore store((base / "store.json").string());
        store.loadSettings();
        EXPECT(store.loadProfile("default"));
        store.saveBangumiAuth("legacy-token", "Legacy", 33);
        EXPECT(store.migrateLegacyProfileToSystemAccount(uidA, "Alice"));
        EXPECT(store.profiles().size() == 1);
        EXPECT(store.profiles().front().id == uidA);
        EXPECT(!fs::exists(base / "profiles" / "default"));
        EXPECT(fs::exists(base / "profiles" / uidA / "store.json"));
        EXPECT(!store.migrateLegacyProfileToSystemAccount(uidB, "Bob"));
        EXPECT(store.activateSystemProfile(uidA, "Alice"));
        EXPECT(store.bangumiAccessToken() == "legacy-token");
        EXPECT(store.activateSystemProfile(uidB, "Bob"));
        EXPECT(store.bangumiAccessToken().empty());
        EXPECT(store.profiles().size() == 2);
    }

    {
        // Multiple legacy profiles: only an unambiguous nickname match moves;
        // old profiles with no matching Switch account are kept untouched.
        const fs::path base = root / "name-match";
        fs::create_directories(base, ec);
        kazumi::LocalStore store((base / "store.json").string());
        store.loadSettings();
        store.renameProfile("default", "kanata", nullptr);
        EXPECT(store.loadProfile("default"));
        store.saveBangumiAuth("token-kanata", "Kanata", 44);
        std::string secondId;
        EXPECT(store.createProfile("档案 2", &secondId, nullptr));
        const std::vector<kazumi::ProfileEntry> accounts{
            {uidA, "kanata"}, {uidB, "Another"}};
        EXPECT(store.migrateLegacyProfilesToSystemAccounts(accounts, uidB) == 1);
        bool movedToken = false;
        bool keptSecond = false;
        for (const auto& entry : store.profiles()) {
            if (entry.id == uidA) movedToken = true;
            if (entry.id == secondId) keptSecond = true;
        }
        EXPECT(movedToken);
        EXPECT(keptSecond);
        EXPECT(store.loadProfile(uidA));
        EXPECT(store.bangumiAccessToken() == "token-kanata");
        EXPECT(store.loadProfile(secondId));
        EXPECT(store.bangumiAccessToken().empty());
    }

    fs::remove_all(root, ec);
}

}  // namespace

static void testUiLayout() {
    kazumi::BangumiItem mondayA;
    mondayA.id = 901;
    mondayA.name = "周一固定样本";
    kazumi::BangumiItem mondayB;
    mondayB.id = 952;
    mondayB.name = "未追样本";
    kazumi::BangumiItem favorite;
    favorite.id = 901;
    const std::vector<kazumi::BangumiItem> timeline{mondayA, mondayB};
    EXPECT(kazumi::filterTimelineItems(timeline, false, {}).size() == 2);
    EXPECT(kazumi::filterTimelineItems(timeline, true, {}).empty());
    const auto followed = kazumi::filterTimelineItems(timeline, true, {favorite});
    EXPECT(followed.size() == 1);
    EXPECT(followed.front().id == 901);
    EXPECT(kazumi::episodeGridColumns(false) == 6);
    EXPECT(kazumi::episodeGridColumns(true) == 1);
    EXPECT(kazumi::posterGridColumns(800) == 3);
    EXPECT(kazumi::posterGridColumns(1280) == 5);
    EXPECT(kazumi::posterGridColumns(1920) == 5);
    EXPECT(kazumi::posterGridColumns(2560) == 6);
    EXPECT(kazumi::settingsSectionCount() == 4);
    EXPECT(std::string(kazumi::settingsSectionTitle(0)) == "外观");
    EXPECT(std::string(kazumi::settingsSectionTitle(1)) == "网络类型");
    EXPECT(std::string(kazumi::settingsSectionTitle(2)) == "播放与弹幕");
    EXPECT(std::string(kazumi::settingsSectionTitle(3)) == "应用");
    EXPECT(kazumi::typography::kHeadlineLarge == 30.0f);
    EXPECT(kazumi::typography::kTitleMedium == 19.0f);
    EXPECT(kazumi::typography::kBodyMedium == 16.0f);
    EXPECT(kazumi::typography::kLabelMedium == 15.0f);
    EXPECT(kazumi::typography::kHeadlineSmall == 24.0f);
    EXPECT(kazumi::typography::kTitleSmall == 18.0f);
    EXPECT(kazumi::typography::kDisplaySmall == 28.0f);
    EXPECT(kazumi::typography::kBodySmall == 14.0f);
    EXPECT(kazumi::typography::kHeadlineLarge > kazumi::typography::kTitleLarge);
    EXPECT(kazumi::typography::kTitleMedium > kazumi::typography::kBodyMedium);
    EXPECT(kazumi::typography::kBodyMedium > kazumi::typography::kLabelMedium);
    EXPECT(kazumi::theme_tokens::kOledBackground == 0x000000);
    EXPECT(kazumi::theme_tokens::kOledSurface == 0x121212);
    EXPECT(kazumi::theme_tokens::kOledSurfaceRaised == 0x181818);
    EXPECT(kazumi::theme_tokens::kOledSurfaceMuted == 0x0C0C0C);
    EXPECT(kazumi::theme_tokens::kOledOutline == 0x3C3C3C);
    EXPECT(kazumi::icons::utf8(kazumi::icons::kChevronRight).size() == 3);
    const auto chevron = kazumi::icons::utf8(kazumi::icons::kChevronRight);
    EXPECT(static_cast<unsigned char>(chevron[0]) == 0xEE);
    EXPECT(static_cast<unsigned char>(chevron[1]) == 0x97);
    EXPECT(static_cast<unsigned char>(chevron[2]) == 0x8C);
    EXPECT(kazumi::icons::utf8(kazumi::icons::kStar) == "\xEE\xA0\xB8");
    EXPECT(kazumi::icons::utf8(kazumi::icons::kStarBorder) == "\xEE\xA0\xBA");
    EXPECT(kazumi::icons::utf8(kazumi::icons::kClose) == "\xEE\x97\x8D");
    EXPECT(kazumi::material::spaceXs * 2 == kazumi::material::spaceSm);
    EXPECT(kazumi::material::spaceSm * 2 == kazumi::material::spaceLg);
    EXPECT(kazumi::material::spaceMd * 2 == kazumi::material::spaceXl);
    EXPECT(kazumi::material::shapeExtraLarge > kazumi::material::shapeLarge);
    EXPECT(kazumi::material::shapeLarge > kazumi::material::shapeMedium);
    EXPECT(kazumi::material::switchCardRadius == 0.0f);
    // 2026-12-21 compact option/settings style. A4 action pills stay large.
    EXPECT(kazumi::material::rowPaddingV == 10.0f);
    EXPECT(kazumi::material::rowPaddingH == 16.0f);
    EXPECT(kazumi::material::rowTitleFontSize == 19.0f);
    EXPECT(kazumi::material::rowSubtitleFontSize == 15.0f);
    EXPECT(kazumi::material::rowSubtitleGap == 3.0f);
    EXPECT(kazumi::material::filterCardPaddingV == 9.0f);
    EXPECT(kazumi::material::filterCardGapX == 8.0f);
    EXPECT(kazumi::material::filterCardGapY == 8.0f);
    EXPECT(kazumi::material::headerActionWidth == 104.0f);
    EXPECT(kazumi::material::headerActionHeight == 34.0f);
    EXPECT(kazumi::material::headerActionFontSize == 16.0f);
    EXPECT(kazumi::icons::kRefresh == 0xE5D5);
    EXPECT(kazumi::icons::kExpandMore == 0xE5CF);
    EXPECT(kazumi::icons::kDelete == 0xE872);
    EXPECT(kazumi::material::chipPaddingV == 7.0f);
    EXPECT(kazumi::material::chipPaddingH == 14.0f);
    EXPECT(kazumi::material::optionChipFontSize == 15.0f);
    EXPECT(kazumi::material::cardDeleteWidth == 56.0f);
    EXPECT(std::fabs(kazumi::material::posterCardHeight - 346.0f) < 0.001f);
    EXPECT(std::fabs(kazumi::material::posterCardWidth - 215.0f) < 0.001f);
    // Five larger cards fit the 1152px content area left by the 88px icon rail.
    EXPECT(5.0f * (kazumi::material::posterCardWidth + 12.0f) <= 1160.0f);
    EXPECT(6.0f * (kazumi::material::posterCardWidth + 12.0f) > 1160.0f);
    EXPECT(std::fabs(kazumi::material::posterTitleFontSize - 20.0f) < 0.001f);
    EXPECT(std::fabs(kazumi::material::posterRatingFontSize - 17.5f) < 0.001f);
    EXPECT(kazumi::posterGridColumns(1263) == 5);
    EXPECT(kazumi::posterGridColumns(1262) == 3);
    EXPECT(kazumi::material::historyCardHeight == 124.0f);
    EXPECT(kazumi::material::historyCoverWidth == 80.0f);
    EXPECT(kazumi::material::historyCoverHeight == 112.0f);
    EXPECT(kazumi::material::historyCoverHeight + 2.0f * kazumi::material::historyCardPaddingV <=
           kazumi::material::historyCardHeight);
    EXPECT(std::fabs(kazumi::material::historyTitleFontSize - 19.0f * 1.15f) < 0.001f);
    EXPECT(kazumi::material::deleteIconSize == 33.0f);
    EXPECT(kazumi::material::deleteIconSize == 22.0f * 1.5f);
    EXPECT(kazumi::material::chipRadius == 0.0f);
    EXPECT(kazumi::material::actionChipPaddingV == 10.0f);
    EXPECT(kazumi::material::actionChipPaddingH == 18.0f);
    EXPECT(kazumi::material::actionChipRadius == 0.0f);
    EXPECT(kazumi::material::actionChipFontSize == 17.0f);
    EXPECT(kazumi::material::switchLogRowRadius == 0.0f);
    EXPECT(kazumi::material::switchCoverRadius == 0.0f);
    EXPECT(kazumi::material::headerActionRadius == 0.0f);
    EXPECT(kazumi::tailLines("a\nb\nc\n", 2) == "b\nc");
    EXPECT(kazumi::tailLines("a\nb\nc\n", 1) == "c");
    EXPECT(kazumi::tailLines("a\nb\nc\n", 10) == "a\nb\nc");
    EXPECT(kazumi::tailLines("solo", 3) == "solo");
    EXPECT(kazumi::tailLines("a\nb", 0).empty());
    const std::string colored = "\x1b[0;34m[INFO]\x1b[0m hello \x1b[0;32m[DEBUG]\x1b[0m world\n";
    EXPECT(kazumi::stripAnsiEscapes(colored) == "[INFO] hello [DEBUG] world\n");
    EXPECT(kazumi::stripAnsiEscapes("plain text").data() != nullptr);
    EXPECT(kazumi::stripAnsiEscapes("plain text") == "plain text");
    EXPECT(kazumi::stripAnsiEscapes("a\x1b[31mred\x1b[0m").find('\x1b') == std::string::npos);
    const std::string logs =
        "[INFO] a\n[WARNING] b\n[ERROR] c\n[INFO] d";
    EXPECT(kazumi::filterLogLines(logs, 0) == logs);
    EXPECT(kazumi::filterLogLines(logs, 1) == "[WARNING] b\n[ERROR] c");
    EXPECT(kazumi::filterLogLines(logs, 2) == "[ERROR] c");
    EXPECT(kazumi::logLineLimitForIndex(0) == 120);
    EXPECT(kazumi::logLineLimitForIndex(1) == 240);
    EXPECT(kazumi::logLineLimitForIndex(2) == 60);
    EXPECT(kazumi::logLineLimitForIndex(3) == 120);
    EXPECT(kazumi::logLineCount("") == 0);
    EXPECT(kazumi::logLineCount("one") == 1);
    EXPECT(kazumi::logLineCount("a\nb\nc") == 3);
    EXPECT(kazumi::clampVolumePercent(-5.0) == 0.0);
    EXPECT(kazumi::clampVolumePercent(95.0) == 95.0);
    EXPECT(kazumi::clampVolumePercent(105.0) == 100.0);
    EXPECT(kazumi::toggledMute(false));
    EXPECT(!kazumi::toggledMute(true));
    EXPECT(kazumi::danmakuOpacityForIndex(0) == 1.0);
    EXPECT(kazumi::danmakuOpacityForIndex(1) == 0.9);
    EXPECT(kazumi::danmakuOpacityForIndex(9) == 0.1);
    EXPECT(kazumi::danmakuOpacityForIndex(10) == 1.0);
    EXPECT(kazumi::kDanmakuOpacityOptionCount == 10);
    EXPECT(kazumi::danmakuOpacityIndexFromValue(1.0) == 0);
    EXPECT(kazumi::danmakuOpacityIndexFromValue(0.7) == 3);
    EXPECT(kazumi::danmakuOpacityIndexFromValue(0.1) == 9);
    EXPECT(kazumi::danmakuSpeedForIndex(0) == 1.0);
    EXPECT(kazumi::danmakuSpeedForIndex(1) == 1.3);
    EXPECT(kazumi::danmakuSpeedForIndex(2) == 0.7);
    EXPECT(kazumi::danmakuSpeedForIndex(3) == 1.0);
    EXPECT(kazumi::playbackFraction(-5.0, 100.0) == 0.0);
    EXPECT(kazumi::playbackFraction(25.0, 100.0) == 0.25);
    EXPECT(kazumi::playbackFraction(140.0, 100.0) == 1.0);
    EXPECT(kazumi::playbackFraction(25.0, 0.0) == 0.0);
    EXPECT(kazumi::progressThumbLeft(0.0, 100.0, 1000.0, 36.0) == -18.0);
    EXPECT(kazumi::progressThumbLeft(25.0, 100.0, 1000.0, 36.0) == 232.0);
    EXPECT(kazumi::progressThumbLeft(100.0, 100.0, 1000.0, 36.0) == 982.0);
    EXPECT(kazumi::gradedSeekRange(0.0) == 5.0);
    EXPECT(kazumi::gradedSeekRange(30.0) == 5.0);
    EXPECT(kazumi::gradedSeekRange(31.0) == 15.0);
    EXPECT(kazumi::gradedSeekRange(300.0) == 30.0);
    EXPECT(kazumi::gradedSeekRange(1200.0) == 60.0);
    EXPECT(kazumi::gradedSeekRange(2000.0) == 100.0);
    EXPECT(std::fabs(kazumi::advanceSeekDrag(100.0, 100.0, 1, 1.0 / 60.0, 1000.0) -
                     100.6666667) < 0.001);
    EXPECT(kazumi::advanceSeekDrag(100.0, 100.0, 0, 1.0 / 60.0, 1000.0) == 100.0);
    EXPECT(kazumi::advanceSeekDrag(5.0, 5.0, -1, 0.25, 1000.0) == 0.0);
    EXPECT(kazumi::advanceSeekDrag(995.0, 995.0, 1, 0.25, 1000.0) == 1000.0);
    EXPECT(kazumi::danmakuFontScaleForIndex(0) == 1.0);
    EXPECT(kazumi::danmakuFontScaleForIndex(1) == 1.25);
    EXPECT(kazumi::danmakuFontScaleForIndex(2) == 1.5);
    EXPECT(kazumi::danmakuFontScaleForIndex(3) == 1.75);
    EXPECT(kazumi::danmakuFontScaleForIndex(4) == 0.5);
    EXPECT(kazumi::danmakuFontScaleForIndex(5) == 0.75);
    EXPECT(kazumi::danmakuFontScaleForIndex(6) == 1.0);
    EXPECT(kazumi::kDanmakuFontOptionCount == 6);
    EXPECT(kazumi::danmakuFontIndexFromValue(0.5) == 4);
    EXPECT(kazumi::danmakuFontIndexFromValue(0.75) == 5);
    EXPECT(kazumi::danmakuFontIndexFromValue(1.0) == 0);
    EXPECT(kazumi::danmakuFontIndexFromValue(1.25) == 1);
    EXPECT(kazumi::danmakuFontIndexFromValue(1.5) == 2);
    EXPECT(kazumi::danmakuFontIndexFromValue(1.75) == 3);
    EXPECT(kazumi::danmakuAreaForIndex(0) == 0.75);
    EXPECT(kazumi::danmakuAreaForIndex(1) == 0.5);
    EXPECT(kazumi::danmakuAreaForIndex(2) == 0.25);
    EXPECT(kazumi::danmakuAreaForIndex(3) == 1.0);
    EXPECT(kazumi::danmakuAreaForIndex(4) == 0.75);
    EXPECT(kazumi::kDanmakuAreaOptionCount == 4);
    EXPECT(kazumi::danmakuAreaIndexFromValue(0.75) == 0);
    EXPECT(kazumi::danmakuAreaIndexFromValue(0.5) == 1);
    EXPECT(kazumi::danmakuAreaIndexFromValue(0.25) == 2);
    EXPECT(kazumi::danmakuAreaIndexFromValue(1.0) == 3);
    EXPECT(kazumi::brightnessForIndex(0) == 1.0);
    EXPECT(kazumi::brightnessForIndex(1) == 0.8);
    EXPECT(kazumi::brightnessForIndex(2) == 0.6);
    EXPECT(kazumi::brightnessForIndex(3) == 1.0);
    EXPECT(kazumi::skipOutroSecondsForIndex(1) == 30.0);
    EXPECT(kazumi::skipOutroSecondsForIndex(2) == 60.0);
    EXPECT(kazumi::shouldSkipOutro(1180.0, 1200.0, 30.0, false));
    EXPECT(!kazumi::shouldSkipOutro(1100.0, 1200.0, 30.0, false));
    EXPECT(!kazumi::shouldSkipOutro(1180.0, 1200.0, 30.0, true));
}

void testBangumiAuthAndRuleImport() {
    MockHttp http;
    kazumi::BangumiApi api(http);
    http.responseBody = R"({"id":424242,"username":"tester","nickname":"测试账号"})";
    auto me = api.fetchMe("secret-token");
    EXPECT(me.ok());
    EXPECT(me.user.id == 424242 && me.user.username == "tester" && me.user.nickname == "测试账号");
    EXPECT(http.lastUrl == "https://api.bgm.tv/v0/me");
    bool hasBearer = false;
    for (const auto& [key, value] : http.lastHeaders)
        if (key == "Authorization" && value == "Bearer secret-token") hasBearer = true;
    EXPECT(hasBearer);
    EXPECT(!api.fetchMe("").ok());
    http.statusCode = 401;
    http.responseBody = "{}";
    EXPECT(!api.fetchMe("bad-token").ok());
    http.statusCode = 200;
    http.responseBody = R"({"username":"missing-id"})";
    EXPECT(!api.fetchMe("token").ok());

    kazumi::BangumiSyncApi sync(http);
    http.responseBody = R"([{"subject_id":101,"type":2},{"subject_id":102,"type":3},{"subject":{"id":103},"type":2},{"subject_id":101,"type":2}])";
    auto doing = kazumi::BangumiSyncApi::parseDoingJson(http.responseBody);
    EXPECT(doing.ok() && doing.doingSubjectIds.size() == 4);
    EXPECT(doing.doingSubjectIds[0] == 101 && doing.doingSubjectIds[2] == 103);
    http.responseBody = R"({"data":[{"id":55,"name":"Sample","interest":{"updatedAt":1700000123}}],"total":1})";
    auto syncedPage = sync.fetchDoing("tester", "secret-token");
    EXPECT(syncedPage.doingSubjectIds.size() == 1 && syncedPage.doingSubjectIds[0] == 55);
    EXPECT(syncedPage.updatedAt.size() == 1 && syncedPage.updatedAt[0] == 1700000123LL);
    // MockHttp repeats this page for all five type buckets, so the deduped
    // entry ends with the last bucket's local status (5=抛弃).
    EXPECT(syncedPage.entries.size() == 1 && syncedPage.entries[0].second == 5);
    EXPECT(http.lastUrl.find("https://next.bgm.tv/p1/collections/subjects?limit=50&offset=0&subjectType=2&type=") == 0);
    http.responseBody = "{}";
    EXPECT(sync.addDoing(55, "secret-token"));
    EXPECT(http.lastMethod == "POST" &&
           http.lastUrl == "https://api.bgm.tv/v0/users/-/collections/55");
    EXPECT(http.lastBody == R"({"type":3,"private":false,"tags":[]})");
    EXPECT(sync.p1TypeToLocal(1) == 1 && sync.p1TypeToLocal(2) == 3 &&
           sync.p1TypeToLocal(3) == 2 && sync.p1TypeToLocal(4) == 4 &&
           sync.p1TypeToLocal(5) == 5);
    EXPECT(sync.localTypeToP1(1) == 1 && sync.localTypeToP1(2) == 3 &&
           sync.localTypeToP1(3) == 2 && sync.localTypeToP1(4) == 4 &&
           sync.localTypeToP1(5) == 5);
    EXPECT(sync.addDoing(56, "secret-token", nullptr, 3));
    EXPECT(http.lastBody == R"({"type":2,"private":false,"tags":[]})");
    EXPECT(sync.removeDoing(55, "secret-token"));
    EXPECT(http.lastMethod == "DELETE" && http.lastUrl.ends_with("/v0/users/-/collections/55"));
    bool syncHasBearer = false;
    for (const auto& [key, value] : http.lastHeaders)
        if (key == "Authorization" && value == "Bearer secret-token") syncHasBearer = true;
    EXPECT(syncHasBearer);
    http.responseBody = R"({"id":55,"name":"Sample","name_cn":"样本","images":{"common":"https://img"},"rating":{"score":8.4}})";
    auto remoteSubject = sync.fetchSubject(55, "secret-token");
    EXPECT(remoteSubject.ok() && remoteSubject.item.displayName() == "样本" &&
           remoteSubject.item.coverUrl == "https://img");
    http.statusCode = 403;
    EXPECT(!sync.addDoing(55, "no-write-token"));
    http.statusCode = 200;

    auto& syncStore = kazumi::LocalStore::instance();
    syncStore.loadFromJsonString("{}");
    kazumi::BangumiItem timedItem;
    timedItem.id = 777;
    timedItem.name = "Timed";
    EXPECT(syncStore.toggleFavorite(timedItem));
    EXPECT(syncStore.setFavoriteStatus(777, 3, 1700000999LL));
    EXPECT(syncStore.favoriteUpdatedAt(777) == 1700000999LL);
    EXPECT(syncStore.loadFromJsonString(syncStore.toJsonString()));
    EXPECT(syncStore.favoriteStatus(777) == 3);
    EXPECT(syncStore.favoriteUpdatedAt(777) == 1700000999LL);
    EXPECT(syncStore.removeFavorite(777));
    const long long tombstone = syncStore.favoriteRemovedAt(777);
    EXPECT(tombstone > 0);
    EXPECT(syncStore.loadFromJsonString(syncStore.toJsonString()));
    EXPECT(syncStore.favoriteRemovedAt(777) == tombstone && !syncStore.isFavorite(777));
    EXPECT(syncStore.toggleFavorite(timedItem));
    EXPECT(syncStore.favoriteRemovedAt(777) == 0 && syncStore.isFavorite(777));
    syncStore.setCoverCacheSizeMb(100);
    EXPECT(syncStore.coverCacheSizeMb() == 100);
    EXPECT(syncStore.loadFromJsonString(syncStore.toJsonString()));
    EXPECT(syncStore.coverCacheSizeMb() == 100);
    syncStore.setCoverCacheSizeMb(37);
    EXPECT(syncStore.coverCacheSizeMb() == 100);
    http.statusCode = 404;
    EXPECT(sync.removeDoing(55, "secret-token"));
    http.statusCode = 200;

    const auto indexed = kazumi::parseRuleIndexNames(
        R"([{"name":"alpha"},{"name":"beta"},{"name":"alpha"},{"name":"../evil"},{"name":"index"},{"name":3}])");
    EXPECT(indexed.size() == 2 && indexed[0] == "alpha" && indexed[1] == "beta");
    const auto dir = std::filesystem::temp_directory_path() / "kazumi_rule_update_test";
    std::filesystem::remove_all(dir);
    const std::string ruleJson =
        R"({"api":"4","type":"anime","name":"HostTestRule","version":"1.0","baseURL":"https://example.invalid","searchURL":"/search?q={keyword}","searchList":"//a","searchName":"text","searchResult":"href","chapterRoads":"//li","chapterResult":"a"})";
    std::string installed;
    std::string error;
    EXPECT(kazumi::installRuleFromText(dir.string(), ruleJson, &installed, &error));
    EXPECT(installed == "HostTestRule");
    EXPECT(kazumi::countRuleFiles(dir.string()) == 1);
    EXPECT(!kazumi::installRuleFromText(dir.string(), "{broken", nullptr, &error));
    EXPECT(std::filesystem::exists(dir / "HostTestRule.json"));
    const std::string unsafe =
        R"({"name":"../escape","baseURL":"https://example.invalid","searchURL":"/s","searchList":"//a","searchName":"t","searchResult":"href"})";
    EXPECT(!kazumi::installRuleFromText(dir.string(), unsafe, nullptr, &error));
    std::filesystem::remove_all(dir);
}

void testAnikotoEnglishSource() {
    using namespace kazumi;
    const std::string searchHtml = R"(
        <a class="name d-title" href="https://anikototv.bz/watch/frieren-c6fbj/ep-1">Frieren: Beyond Journey&#039;s End</a>
        <a class="name d-title" href="/watch/frieren-s2-cp7ym/ep-1">Frieren Season 2</a>
        <a class="poster" href="/watch/should-not-leak/ep-1">Poster</a>
    )";
    const auto hits = parseAnikotoSearchHtml(searchHtml, "https://anikototv.to");
    EXPECT(hits.size() == 2);
    EXPECT(hits[0].title == "Frieren: Beyond Journey's End");
    EXPECT(hits[0].detailUrl == "https://anikototv.bz/watch/frieren-c6fbj/ep-1");
    EXPECT(hits[1].detailUrl == "https://anikototv.to/watch/frieren-s2-cp7ym/ep-1");

    EXPECT(parseAnikotoWatchAnimeId(
               R"(<html><div id="watch-main" class="watch" data-id="6351" data-ep-name="1"></div></html>)") ==
           "6351");
    EXPECT(parseAnikotoWatchAnimeId("<div class='page'></div>").empty());

    const std::string episodesHtml = R"(
        <li title="The Journey&#39;s End"><a href="#" data-num="1" data-sub="1" data-dub="1"
          data-ids="FIRST_IDS"><b>1</b><span class="d-title">The Journey&#39;s End</span></a></li>
        <li title="Second"><a href="#" data-num="2" data-sub="1" data-ids="SECOND_IDS"><b>2</b>
          <span class="d-title">Second</span></a></li>
    )";
    std::string error;
    const auto episodes = parseAnikotoEpisodeHtml(episodesHtml, &error);
    EXPECT(error.empty() && episodes.size() == 2);
    EXPECT(episodes[0].number == 1 && episodes[0].hasSub &&
           episodes[0].dataIds == "FIRST_IDS");
    EXPECT(episodes[0].hasDub);
    EXPECT(!episodes[1].hasDub);
    EXPECT(episodes[0].title == "Episode 1 · The Journey's End");
    EXPECT(episodes[1].number == 2 && episodes[1].title == "Episode 2 · Second");

    const std::string serversHtml = R"(
        <div class="servers"><div class="type" data-type="sub">
          <ul><li data-link-id="sublink">Vidstream-2</li><li data-link-id="sub2">HD-2</li></ul>
        </div><div class="type" data-type="dub">
          <ul><li data-link-id="dublink">Vidstream-2</li></ul>
        </div></div>
    )";
    const auto servers = parseAnikotoServerHtml(serversHtml);
    EXPECT(servers.size() == 3);
    EXPECT(servers[0].type == "sub" && servers[0].name == "Vidstream-2" &&
           servers[0].linkId == "sublink");
    EXPECT(servers[2].type == "dub" && servers[2].linkId == "dublink");

    EXPECT(parseAnikotoEmbedDataId(
               R"(<div id="player" class="player" data-id="13461"></div>)") == "13461");

    // Real live payload captured from MegaPlay. It exercises AES-256-CBC,
    // PKCS#7 unpadding, URL-safe base64, and the nested encrypted JSON.
    const std::string sourceJson =
        R"({"enc":"wdeBruh3qqn_i5wUNnyaPeszCWOSwpWUeahtm-fVxGZ7EdhihXYXEf7s3JevTkaYzf-lUIPeknVQl3E8YH09IIieJ4VUQ9pi6ZGE6wLrlQp4ls-7GVHjUemEA_sXx6guTExw97Z1zBlosM_nM9J5L3aamKq5w03EqPvrwo-yImc","tracks":[{"kind":"captions","label":"Arabic","file":"https://cdn.example/ara.vtt"},{"kind":"captions","label":"English","file":"https://cdn.example/eng.vtt"}]})";
    const auto payload = parseMegaPlaySourceJson(sourceJson);
    EXPECT(payload.ok());
    EXPECT(payload.videoUrl ==
           "https://fetch1.nexabloom.top/anime/bb6d2babd7797d94d8f4a8600bc9b44e/"
           "b7d51fb7e838ee9b60dcdb34b953bc07/master.m3u8");
    EXPECT(payload.subtitles.size() == 1 && payload.subtitles[0].label == "English" &&
           payload.subtitles[0].language == "en" &&
           payload.subtitles[0].url == "https://cdn.example/eng.vtt");

    const auto withoutEnglish = parseMegaPlaySourceJson(
        R"({"sources":{"file":"https://cdn.example/master.m3u8"},"tracks":[{"kind":"captions","label":"Spanish","file":"https://cdn.example/spa.vtt"}]})");
    EXPECT(!withoutEnglish.ok());
    EXPECT(withoutEnglish.error.find("英语") != std::string::npos);
    EXPECT(decryptMegaPlayEncryptedSource("not-a-valid-cipher").empty());

    const auto rule = makeAnikotoEnglishRule();
    EXPECT(isAnikotoEnglishRule(rule));
    EXPECT(std::string(rule.name).find("English") != std::string::npos);
    EXPECT(!isAnikotoEnglishDubRule(rule));

    const auto dubRule = makeAnikotoEnglishDubRule();
    EXPECT(isAnikotoEnglishRule(dubRule));
    EXPECT(isAnikotoEnglishDubRule(dubRule));
    EXPECT(std::string(dubRule.name).find("dub") != std::string::npos);

    struct AnikotoHttp : MockHttp {
        kazumi::HttpResponse send(const kazumi::HttpRequest& req) override {
            lastUrl = req.url;
            lastMethod = req.method;
            lastBody = req.body;
            lastHeaders = req.headers;
            if (req.url.find("/search?keyword=") != std::string::npos) {
                return {200,
                        R"(<a class="name d-title" href="https://anikototv.bz/watch/frieren-c6fbj/ep-1">Frieren: Beyond Journey&#039;s End</a>)",
                        ""};
            }
            if (req.url.find("/watch/frieren-c6fbj/ep-1") != std::string::npos) {
                return {200, R"(<div id="watch-main" data-id="6351"></div>)", ""};
            }
            if (req.url.find("/ajax/episode/list/6351") != std::string::npos) {
                return {200,
                        R"({"status":200,"result":"<a href='#' data-num='1' data-sub='1' data-dub='1' data-ids='EP1'><b>1</b><span class='d-title'>The Journey</span></a>"})",
                        ""};
            }
            if (req.url.find("/ajax/server/list?servers=") != std::string::npos) {
                return {200,
                        R"({"status":200,"result":"<div class='type' data-type='sub'><ul><li data-link-id='sublink'>Vidstream-2</li></ul></div><div class='type' data-type='dub'><ul><li data-link-id='dublink'>Vidstream-2</li></ul></div>"})",
                        ""};
            }
            if (req.url.find("/ajax/server?get=dublink") != std::string::npos) {
                return {200,
                        R"({"status":200,"result":{"url":"https://embed.test/e/dub"}})",
                        ""};
            }
            if (req.url.find("/ajax/server?get=sublink") != std::string::npos) {
                return {200,
                        R"({"status":200,"result":{"url":"https://embed.test/e/sub"}})",
                        ""};
            }
            if (req.url == "https://embed.test/e/dub") {
                return {200, R"(<div data-id="666"></div>)", ""};
            }
            if (req.url == "https://embed.test/e/sub") {
                return {200, R"(<div data-id="555"></div>)", ""};
            }
            if (req.url.find("https://embed.test/stream/getSources?id=") != std::string::npos) {
                return {200,
                        R"({"sources":{"file":"https://cdn.test/master.m3u8"},"tracks":[{"kind":"captions","label":"English","file":"https://cdn.test/eng.vtt"}]})",
                        ""};
            }
            return {404, "", "unexpected URL: " + req.url};
        }
    };
    AnikotoHttp anikotoHttp;
    BangumiItem item;
    item.name = "葬送のフリーレン";
    item.nameCn = "葬送的芙莉莲";

    const auto subResult = queryAnikotoEnglishForSubject(anikotoHttp, 0, item);
    EXPECT(subResult.ok());
    EXPECT(subResult.ruleName == anikotoEnglishRuleName());
    EXPECT(subResult.roads.size() == 1);
    EXPECT(subResult.roads.size() == 1 && subResult.roads[0].name == "English · Vidstream-2");
    EXPECT(subResult.roads.size() == 1 && subResult.roads[0].episodes.size() == 1);
    EXPECT(subResult.roads.size() == 1 &&
           subResult.roads[0].episodes[0].playUrl.find("type=dub") == std::string::npos);

    const auto dubResult = queryAnikotoEnglishForSubject(anikotoHttp, 1, item, true);
    EXPECT(dubResult.ok());
    EXPECT(dubResult.ruleName == anikotoEnglishDubRuleName());
    EXPECT(dubResult.roads.size() == 1);
    EXPECT(dubResult.roads.size() == 1 && dubResult.roads[0].name == "English dub · Vidstream-2");
    EXPECT(dubResult.roads.size() == 1 && dubResult.roads[0].episodes.size() == 1);
    EXPECT(dubResult.roads.size() == 1 &&
           dubResult.roads[0].episodes[0].playUrl.find("type=dub") != std::string::npos);

    if (!subResult.roads.empty() && !subResult.roads[0].episodes.empty()) {
        const auto resolved =
            resolveAnikotoEnglishEpisode(anikotoHttp, subResult.roads[0].episodes[0].playUrl);
        EXPECT(resolved.ok());
        EXPECT(resolved.url == "https://cdn.test/master.m3u8");
        EXPECT(resolved.resolverName == "anikoto-english");
        EXPECT(resolved.subtitles.size() == 1 && resolved.subtitles[0].label == "English");
    }
    if (!dubResult.roads.empty() && !dubResult.roads[0].episodes.empty()) {
        const auto resolved =
            resolveAnikotoEnglishEpisode(anikotoHttp, dubResult.roads[0].episodes[0].playUrl);
        EXPECT(resolved.ok());
        EXPECT(resolved.url == "https://cdn.test/master.m3u8");
        EXPECT(resolved.resolverName == "anikoto-english-dub");
        EXPECT(resolved.subtitles.size() == 1 && resolved.subtitles[0].label == "English");
    }

    const std::string subtitleUrl = "https://cdn.example/subtitles/eng-2.vtt";
    EXPECT(subtitleCacheFileName(subtitleUrl) == subtitleCacheFileName(subtitleUrl));
    EXPECT(subtitleCacheFileName(subtitleUrl).size() == 20);
    EXPECT(subtitleCachePath(subtitleUrl).find("sdmc:/switch/KazumiNX/cache/subtitles/") == 0);
    EXPECT(looksLikeVttSubtitle("WEBVTT\n\n00:00:01.000 --> 00:00:02.000\nHello\n"));
    EXPECT(looksLikeVttSubtitle("\xEF\xBB\xBF\r\nWEBVTT\r\n\r\n00:01.000 --> 00:02.000\r\nHi\r\n"));
    EXPECT(!looksLikeVttSubtitle("<html>challenge</html>"));
    EXPECT(!looksLikeVttSubtitle("WEBVTT\n\nno cues"));
}

void testUiLanguagesAndPersistence() {
    using namespace kazumi;
    setUiLanguage(UiLanguage::ZhHans);
    EXPECT(uiLanguage() == UiLanguage::ZhHans);
    EXPECT(uiLanguageName(uiLanguage()) == std::string("简体中文"));
    EXPECT(std::string(uiLanguageBorealisLocale(UiLanguage::ZhHans)) == "zh-Hans");
    EXPECT(uiText("外观") == "外观");
    EXPECT(uiText("Anime title 进击的巨人") == "Anime title 进击的巨人");

    setUiLanguage(nextUiLanguage(UiLanguage::ZhHans));
    EXPECT(uiLanguage() == UiLanguage::ZhHant);
    EXPECT(uiLanguageCode(uiLanguage()) == std::string("zh-Hant"));
    EXPECT(std::string(uiLanguageBorealisLocale(UiLanguage::ZhHant)) == "zh-Hant");
    EXPECT(uiText("外观") == "外觀");
    EXPECT(uiText("分类：{0}").rfind("分類：", 0) == 0);
    EXPECT(uiFormat("分类：{0}", {"在看"}) == "分類：在看");
    EXPECT(uiText("还没有词条的番剧标题") == "還沒有詞條的番劇標題");
    EXPECT(uiText("选择档案") == "選擇檔案");
    EXPECT(uiText("谁来游玩") == "誰來遊玩");
    EXPECT(uiFormat("已登录 Bangumi：{0}", {"A"}) == "已登錄 Bangumi：A");
    EXPECT(uiText("未登录 Bangumi") == "未登錄 Bangumi");
    EXPECT(uiText("上次游玩") == "上次遊玩");
    EXPECT(uiFormat("本地账户 {0}", {"1"}) == "本地賬戶 1");
    EXPECT(uiText("删除档案") == "刪除檔案");
    EXPECT(uiFormat("档案 {0}", {"2"}) == "檔案 2");

    setUiLanguage(nextUiLanguage(UiLanguage::ZhHant));
    EXPECT(uiLanguage() == UiLanguage::English);
    EXPECT(uiLanguageCode(uiLanguage()) == std::string("en"));
    EXPECT(std::string(uiLanguageBorealisLocale(UiLanguage::English)) == "en-US");
    EXPECT(uiText("外观") == "Appearance");
    EXPECT(uiText("推荐") == "Recommended");
    EXPECT(uiText("回到顶部") == "Back to top");
    EXPECT(uiText("音量 +") == "Volume +");
    EXPECT(uiText("弹幕速度") == "Danmaku speed");
    EXPECT(uiText("管理档案") == "Manage profiles");
    EXPECT(uiText("谁来游玩") == "Who's playing?");
    EXPECT(uiText("未命名档案") == "Unnamed profile");
    EXPECT(uiText("未登录 Bangumi") == "Not signed in to Bangumi");
    EXPECT(uiText("已登录 Bangumi") == "Signed in to Bangumi");
    EXPECT(uiFormat("已登录 Bangumi：{0}", {"A"}) == "Signed in to Bangumi: A");
    EXPECT(uiText("上次游玩") == "Last played");
    EXPECT(uiText("首次进入时自动创建本地档案") ==
           "A local profile is created automatically on first entry");
    EXPECT(uiText("上次使用") == "Last used");
    EXPECT(uiText("未登录") == "Not signed in");
    EXPECT(uiText("确定") == "OK");
    EXPECT(uiText("档案数据损坏，已保留备份并使用空档案") ==
           "Profile data was damaged. A backup was kept and an empty profile is being used.");
    EXPECT(uiFormat("档案 {0}", {"2"}) == "Profile 2");
    EXPECT(uiText("界面语言：{0}") == "Interface language: {0}");
    EXPECT(uiFormat("界面语言：{0}", {"English"}) == "Interface language: English");
    EXPECT(uiFormat("分类：{0}", {"在看"}) == "Collection: 在看");
    EXPECT(uiText("Anime title 进击的巨人") == "Anime title 进击的巨人");
    EXPECT(uiLanguageFromCode("zh-TW") == UiLanguage::ZhHant);
    EXPECT(uiLanguageFromCode("en-US") == UiLanguage::English);
    EXPECT(uiLanguageFromCode("unknown") == UiLanguage::ZhHans);
    setUiLanguage(UiLanguage::ZhHans);

    auto& store = LocalStore::instance();
    store.loadFromJsonString("{}");
    EXPECT(store.uiLanguageCode() == "zh-Hans");
    store.setUiLanguageCode("zh-Hant");
    EXPECT(store.loadFromJsonString(store.toJsonString()));
    EXPECT(store.uiLanguageCode() == "zh-Hant");
    store.setUiLanguageCode("en");
    EXPECT(store.loadFromJsonString(store.toJsonString()));
    EXPECT(store.uiLanguageCode() == "en");
    store.setUiLanguageCode("fr");
    EXPECT(store.uiLanguageCode() == "en");
    store.setEnglishTitle(400602, "Frieren: Beyond Journey's End");
    EXPECT(store.loadFromJsonString(store.toJsonString()));
    EXPECT(store.englishTitle(400602) == "Frieren: Beyond Journey's End");
    EXPECT(store.englishTitle(400603).empty());
    store.setEnglishTitle(400602, "Frieren: Beyond Journey's End");
    store.loadFromJsonString("{}");
    EXPECT(store.englishTitle(400602).empty());

    EXPECT(animeTitleForLanguage("葬送的芙莉莲", "葬送のフリーレン", "",
                                 TitleLanguage::ZhHant) == "葬送的芙莉蓮");
    EXPECT(animeTitleForLanguage("葬送的芙莉莲", "葬送のフリーレン", "Frieren: Beyond Journey's End",
                                 TitleLanguage::English) == "Frieren: Beyond Journey's End");
    EXPECT(animeTitleForLanguage("海贼王", "ONE PIECE", "", TitleLanguage::English) ==
           "ONE PIECE");
    EXPECT(animeTitleForLanguage("葬送的芙莉莲", "葬送のフリーレン", "",
                                 TitleLanguage::English) == "葬送的芙莉莲");
    kazumi::BangumiItem titleItem;
    titleItem.name = "Frieren: Beyond Journey's End";
    titleItem.nameCn = "葬送的芙莉莲";
    setUiLanguage(UiLanguage::ZhHant);
    EXPECT(displayAnimeTitle(titleItem) == "葬送的芙莉蓮");
    setUiLanguage(UiLanguage::English);
    EXPECT(displayAnimeTitle(titleItem) == "Frieren: Beyond Journey's End");
    setUiLanguage(UiLanguage::ZhHans);
    EXPECT(titleLanguageForUi(UiLanguage::ZhHans) == TitleLanguage::ZhHans);
    EXPECT(titleLanguageForUi(UiLanguage::ZhHant) == TitleLanguage::ZhHant);
    EXPECT(titleLanguageForUi(UiLanguage::English) == TitleLanguage::English);
    EXPECT(looksLikeEnglishText("Hello world"));
    EXPECT(!looksLikeEnglishText("你好"));
    EXPECT(!looksLikeEnglishText("Hello 中文"));

    EXPECT(parseAnimekoEnglishAlias(
               R"({"aliases":["葬送的芙莉莲","Frieren: Beyond Journey's End","Sousou no Frieren"]})") ==
           "Frieren: Beyond Journey's End");
    EXPECT(parseAnimekoEnglishAlias("{}").empty());

    setUiLanguage(UiLanguage::English);
    EXPECT(localizeAnimeTag("治愈") == "Healing");
    EXPECT(localizeAnimeTag("漫画改") == "Manga Adaptation");
    EXPECT(localizeAnimeTag("2023年10月") == "October 2023");
    EXPECT(localizeAnimeTag("斋藤圭一郎") == "Keiichiro Saito");
    EXPECT(localizeAnimeTag("MADHouse") == "MADHouse");
    EXPECT(localizeAnimeRelation("续集") == "Sequel");
    EXPECT(localizeAnimeRelation("衍生") == "Spin-off");
    EXPECT(localizeAnimeRelation("联动") == "Crossover");
    EXPECT(localizeAnimeRelation("某个未知中文关系") == "Related");
    setUiLanguage(UiLanguage::ZhHant);
    EXPECT(localizeAnimeTag("治愈") == "治癒");
    EXPECT(localizeAnimeRelation("续集") == "續集");
    setUiLanguage(UiLanguage::ZhHans);
    EXPECT(localizeAnimeTag("治癒") == "治愈");
    EXPECT(localizeAnimeRelation("續集") == "续集");
}

int main() {
    testBangumiFallback();
    testBangumiCalendar();
    testBangumiTrending();
    testBangumiSearchFallback();
    testDanmakuParsing();
    testStaticResolver();
    testRuleEngine();
    testKazumiApiRule();
    testXPathCompatibility();
    testEpisodeOrderNormalization();
    testAnimekoDanmakuMultiSource();
    testAnimekoPlaybackSources();
    testBundledRulesParse();
    testTitleMatching();
    testSourceSelection();
    testEpisodeFallbackPlan();
    testQueryRuleForSubject();
    testLocalStore();
    testMultiProfileStore();
    testSystemAccountProfiles();
    testBangumiAuthAndRuleImport();
    testUiLayout();
    testAnikotoEnglishSource();
    testUiLanguagesAndPersistence();

    if (gFailures == 0) {
        std::cout << "[PASS] all kazumi_core tests passed\n";
        return 0;
    }
    std::cerr << "[FAIL] " << gFailures << " assertion(s) failed\n";
    return 1;
}
