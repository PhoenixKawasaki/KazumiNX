// Linked in place of curl_http.cpp only for the offline emulator package.
#include "core/curl_http.hpp"

#include <chrono>
#include <fstream>
#include <iterator>
#include <thread>

namespace kazumi {
CurlHttpClient::CurlHttpClient(std::string) {}

HttpResponse CurlHttpClient::send(const HttpRequest& req) {
    using namespace std::chrono_literals;
    const auto& url = req.url;
    // Offline video-source update subscription used by the UI replay.
    if (url.find("KazumiRules") != std::string::npos && url.ends_with("/index.json"))
        return {200, R"([{"name":"FixtureRule","version":"1.0"}])", {}};
    if (url.find("KazumiRules") != std::string::npos && url.ends_with("/FixtureRule.json"))
        return {200,
                R"({"api":"4","type":"anime","name":"FixtureRule","version":"1.0","baseURL":"https://example.invalid","searchURL":"/search?q={keyword}","searchList":"//a","searchName":"text","searchResult":"href","chapterRoads":"//li","chapterResult":"a"})",
                {}};
    if (url.ends_with("/calendar"))
        return {200, R"({"1":[{"subject":{"id":901,"name":"周一固定样本"}}]})", {}};
    // The primary and fallback must observe the same scenario per refresh.
    // BangumiApi::fetchTrending asks /popular/subjects first and only falls
    // back to /trending/subjects, so the per-refresh counter keys off the
    // primary; the fallback reuses the attempt already in flight.
    static int attempt = 0;
    if (url.find("/popular/subjects") != std::string::npos &&
        url.find("offset=70") != std::string::npos) {
        return {200,
                R"({"data":[{"id":972,"name":"有效图片","images":{"common":"fixture:valid"}},{"id":973,"name":"日常分类样本B","images":{"common":"fixture:valid"}}]})",
                {}};
    }
    if (url.find("/popular/subjects") != std::string::npos &&
        url.find("tag=") != std::string::npos) {
        return {200,
                R"({"data":[{"id":950,"name":"日常分类样本A","images":{"common":"fixture:valid"}},{"id":951,"name":"日常分类样本B","images":{"common":"fixture:valid"}}]})",
                {}};
    }
    if (url.find("api.bgm.tv/v0/search/subjects") != std::string::npos) {
        return {200,
                R"({"data":[{"id":980,"name":"有效图片","images":{"common":"fixture:valid"}},{"id":981,"name":"日常分类样本B","images":{"common":"fixture:valid"}}]})",
                {}};
    }
    if (url.find("/trending/subjects") != std::string::npos ||
        url.find("/popular/subjects") != std::string::npos) {
        if (url.find("/popular/subjects") != std::string::npos) ++attempt;
        if (attempt == 1) return {200, R"({"data":[]})", {}};
        if (attempt == 2) return {503, {}, {}};
        std::this_thread::sleep_for(2500ms);
        // 70 张卡片（subject-902..971）：前 4 张覆盖 有效/损坏/无封面/延迟 场景，
        // 其余 66 张各带独立 fixture:cover-{id} URL —— 68 个成功缓存条目
        // 超过 64 容量，用于 08 封面缓存淘汰验证（cache_walk 触发时走查）。
        std::string body = R"({"data":[
            {"id":902,"name":"有效图片","images":{"common":"fixture:valid"}},
            {"id":903,"name":"损坏图片","images":{"common":"fixture:bad"}},
            {"id":904,"name":"无封面"},
            {"id":905,"name":"延迟图片","images":{"common":"fixture:slow"}})";
        for (int id = 906; id <= 971; ++id) {
            body += ",{\"id\":" + std::to_string(id) +
                    ",\"name\":\"走查样本-" + std::to_string(id) +
                    "\",\"images\":{\"common\":\"fixture:cover-" + std::to_string(id) + "\"}}";
        }
        body += "]}";
        return {200, body, {}};
    }
    if (url == "fixture:bad") return {200, "corrupt image", {}};
    if (url == "fixture:valid" || url == "fixture:slow") {
        if (url == "fixture:slow") std::this_thread::sleep_for(1500ms);
        std::ifstream file("romfs:/img/sys/wifi_3_light.png", std::ios::binary);
        return {200, std::string(std::istreambuf_iterator<char>(file), {}), {}};
    }
    if (url.starts_with("fixture:cover-")) {
        std::ifstream file("romfs:/img/sys/wifi_2_light.png", std::ios::binary);
        return {200, std::string(std::istreambuf_iterator<char>(file), {}), {}};
    }
    if (url.find("/search/") != std::string::npos)
        return {200, R"(<div class="search"><ul><li><h3><a href="/detail/902/">有效图片</a></h3></li></ul></div>)", {}};
    if (url.ends_with("/detail/902/"))
        return {200, R"(<div class="playlist"><div class="row"><ul><li><a href="/play/902/">第1集</a></li></ul></div></div>)", {}};
    if (url.starts_with("https://api.bgm.tv/v0/subjects/") &&
        url.ends_with("/characters")) {
        return {200,
                R"([{"id":1,"name":"样本角色A","relation":"主角","images":{"grid":"fixture:valid"},"actors":[{"id":11,"name":"样本声优A"}]},{"id":2,"name":"样本角色B","relation":"配角","images":{"grid":"fixture:valid"},"actors":[{"id":12,"name":"样本声优B"},{"id":13,"name":"样本声优C"}]}])",
                {}};
    }
    if (url.starts_with("https://api.bgm.tv/v0/subjects/") &&
        url.ends_with("/subjects")) {
        return {200,
                R"([{"id":960,"type":2,"name":"有效图片","name_cn":"日常分类样本A","relation":"日常","images":{"large":"fixture:valid"}},{"id":961,"type":2,"name":"日常分类样本B","name_cn":"","relation":"日常","images":{"large":"fixture:valid"}},{"id":962,"type":1,"name":"书籍样本","name_cn":"","relation":"原作","images":{}}])",
                {}};
    }
    if (url.starts_with("https://next.bgm.tv/p1/subjects/") &&
        url.find("/comments") != std::string::npos) {
        if (url.find("offset=2") != std::string::npos) {
            return {200,
                    R"({"total":4,"list":[{"id":3,"user":{"nickname":"样本C"},"rate":8,"comment":"日常分类样本C"},{"id":4,"user":{"nickname":"样本D"},"rate":7,"comment":"日常分类样本D"}]})",
                    {}};
        }
        return {200,
                R"({"total":4,"list":[{"id":1,"user":{"nickname":"样本A"},"rate":8,"comment":"日常分类样本A"},{"id":2,"user":{"nickname":"样本B"},"rate":7,"comment":"日常分类样本B"}]})",
                {}};
    }
    if (url.starts_with("https://api.bgm.tv/v0/subjects/")) {
        return {200,
                R"({"id":950,"summary":"详情样本简介","tags":[{"name":"日常","count":1234},{"name":"原创","count":567}],"infobox":[{"key":"导演","value":"测试监督"},{"key":"动画制作","value":"测试制作"},{"key":"话数","value":"12"}]})",
                {}};
    }
    // Auto-selection fixture: mgnacg uses API search + XPath chapters. Return
    // a wrong-season hit first so ranking (not search order) must pick id 982.
    if (url.find("mgnacg.com/index.php/ajax/suggest") != std::string::npos) {
        return {200,
                R"({"code":1,"list":[{"id":111,"name":"有效图片 第二季"},{"id":982,"name":"有效图片"}]})",
                {}};
    }
    if (url == "https://www.mgnacg.com/media/982") {
        return {200,
                R"(<ul class="anthology-list-play size"><li><a href="/media/bangumi/982-1-1">第1话</a></li><li><a href="/media/bangumi/982-1-2">第2话</a></li></ul>)",
                {}};
    }
    if (url.find("mgnacg.com/media/bangumi/982-1-") != std::string::npos) {
        return {200,
                R"(<html><body><video src="http://127.0.0.1:1/test.mp4"></video></body></html>)",
                {}};
    }
    return {404, {}, "unmapped offline request"};
}
}  // namespace kazumi
