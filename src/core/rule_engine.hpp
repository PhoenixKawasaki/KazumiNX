#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/http.hpp"

namespace kazumi {

// Kazumi API-level 9/10 rule schema (see upstream lib/plugins/api_rule_config.dart).
// Plain XPath rules leave these fields at their defaults.
struct ApiRequestConfig {
    std::string method = "GET";
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::vector<std::pair<std::string, std::string>> query;
    std::string bodyType = "none";  // none | json | form
    std::string bodyJson;           // serialized JSON template, empty when absent
};

struct ApiSearchConfig {
    ApiRequestConfig request;
    std::string listPath = "$.data[*]";
    std::string namePath = "$.name";
    std::string sourcePath = "$.url";
    std::string sourceTemplate;
};

struct ApiEpisodePageConfig {
    std::string url;
    std::vector<std::pair<std::string, std::string>> query;
};

struct ApiChapterConfig {
    ApiRequestConfig request;
    std::string format = "nested";  // nested | delimited
    std::string roadsPath = "$.data.roads[*]";
    std::string roadNamePath = "$.name";
    std::string episodesPath = "$.episodes[*]";
    std::string episodeNamePath = "$.name";
    std::string episodeUrlPath = "$.url";
    std::string roadNamesPath;
    std::string roadEpisodesPath;
    std::string roadSeparator = "$$$";
    std::string episodeSeparator = "#";
    std::string fieldSeparator = "$";
    std::map<std::string, std::string> variables;
    bool hasEpisodePage = false;
    ApiEpisodePageConfig episodePage;
};

struct AntiCrawlerConfig {
    bool enabled = false;
    int captchaType = 1;
    std::string captchaImage;
    std::string captchaInput;
    std::string captchaButton;
    int captchaDetectType = 1;
    std::string captchaDetectValue;
    std::string captchaScript;
};

struct KazumiRule {
    std::string name;
    std::string baseUrl;
    std::string searchUrl;
    std::string searchList;
    std::string searchName;
    std::string searchResult;
    std::string chapterRoads;
    std::string chapterResult;
    std::string userAgent;
    std::string referer;
    bool usePost = false;
    bool antiCrawler = false;
    // True when the site's play page only exposes a JS/WebView player and the
    // static HTML resolver cannot produce a video URL. Such rules remain
    // selectable for browsing episodes, but automatic source selection and
    // playback fallback skip them instead of paying timeouts for every road.
    bool staticVideoUnsupported = false;
    std::string searchMode = "xpath";   // xpath | api
    std::string chapterMode = "xpath";  // xpath | api
    AntiCrawlerConfig antiCrawlerConfig;
    ApiSearchConfig searchApiConfig;
    ApiChapterConfig chapterApiConfig;
};

struct SearchHit {
    std::string title;
    std::string detailUrl;
};

struct EpisodeItem {
    int index = 0;  // 1-based
    std::string title;
    std::string playUrl;
};

struct Road {
    std::string name;
    std::vector<EpisodeItem> episodes;
};

// Extract a 1-based episode number from labels such as "5", "第5集",
// "第01话 标题", "EP05". Returns 0 when the title is not a numbered episode.
int episodeNumberFromTitle(const std::string& title);

// Some sites list episodes newest-first (DM84 returns 11,10,...,1). The app's
// episode.index is used as the logical episode number for history, danmaku and
// cross-source fallback, so never leave it tied to the site's display order.
// When every title has a distinct number, assign index from the title and sort
// ascending; otherwise keep the original ordinal order unchanged.
void normalizeEpisodeOrder(std::vector<EpisodeItem>& episodes);

struct RuleParseResult {
    KazumiRule rule;
    std::string error;
    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct SearchResult {
    std::vector<SearchHit> hits;
    std::string error;
    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct RoadsResult {
    std::vector<Road> roads;
    std::string error;
    [[nodiscard]] bool ok() const { return error.empty(); }
};

class RuleEngine {
public:
    explicit RuleEngine(IHttpClient& http);

    static RuleParseResult parseRuleJson(const std::string& jsonText);
    static std::string resolveUrl(const std::string& baseUrl, const std::string& href);
    static std::string urlEncode(const std::string& text);

    // 0 keeps HttpRequest's default (15s). Auto-selection lowers this so a
    // dead source cannot stall the whole search sweep.
    void setTimeoutSec(int seconds) { timeoutSec_ = seconds > 0 ? seconds : 0; }

    SearchResult search(const KazumiRule& rule, const std::string& keyword);
    RoadsResult fetchRoads(const KazumiRule& rule, const std::string& detailUrl);

    // Pure parsers (host-testable without network)
    static SearchResult parseSearchHtml(const KazumiRule& rule, const std::string& html);
    static RoadsResult parseRoadsHtml(const KazumiRule& rule, const std::string& html);
    static SearchResult parseApiSearchJson(const KazumiRule& rule, const std::string& jsonText);
    static RoadsResult parseApiRoadsJson(const KazumiRule& rule, const std::string& jsonText,
                                         const std::string& source);

private:
    IHttpClient& http_;
    int timeoutSec_ = 0;
};

}  // namespace kazumi
