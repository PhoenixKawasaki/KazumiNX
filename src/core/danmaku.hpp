#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/http.hpp"

namespace kazumi {

// Aligned with Kazumi DanmakuEntry / DanDanPlay comment format
struct DanmakuEntry {
    double time = 0.0;       // seconds
    int type = 1;            // 1 = scroll, 4 = bottom, 5 = top
    uint32_t colorRgb = 0xFFFFFF;
    std::string message;
    std::string source;
};

struct DanmakuResult {
    std::vector<DanmakuEntry> entries;
    std::string error;

    [[nodiscard]] bool ok() const { return error.empty(); }
};

struct DanDanEpisode {
    std::string episodeId;    // 可直接用于 /comment/{episodeId}
    std::string episodeTitle;
    std::string episodeNumber;  // 弹弹 play 的集号（可能为 "29"、"S1" 等）
};

struct DanDanAnime {
    int animeId = 0;
    int type = 0;             // dandanplay 类型，2 = TV 连载
    int episodeCount = 0;
    std::string animeTitle;
    std::vector<DanDanEpisode> episodes;
};

class DanmakuApi {
public:
    explicit DanmakuApi(IHttpClient& http);

    // 弹弹play 开放 API 凭证（AppId/AppKey，来自 SD 卡 dandanplay.txt）。
    // 未设置时按匿名请求尝试（部分端点可能返回 401/403）。
    void setCredentials(const std::string& appId, const std::string& appKey);
    [[nodiscard]] bool hasCredentials() const { return !appId_.empty() && !appKey_.empty(); }
    // 默认官方域名。公共中转（danmu_api 兼容服务）走同样的评论/详情接口。
    void setBaseUrl(std::string baseUrl);

    // Map Bangumi.tv subject ID -> DanDanPlay anime ID (returns 0 on failure)
    int getDanDanIdByBgmId(int bgmSubjectId, std::string* error = nullptr);

    // 按关键词搜索番剧与剧集列表（用于 bgmId 映射失败的关键词兜底）
    bool searchEpisodes(const std::string& keyword, std::vector<DanDanAnime>& out,
                        std::string* error = nullptr);
    // danmu_api 兼容中转支持的端点：/api/v2/search/anime + /api/v2/bangumi/{id}
    bool searchAnime(const std::string& keyword, std::vector<DanDanAnime>& out,
                     std::string* error = nullptr);
    bool fetchEpisodes(int dandanAnimeId, std::vector<DanDanEpisode>& out,
                       std::string* error = nullptr);

    // Fetch episode comments using DanDanPlay convention: {animeId}{episode:04d}
    DanmakuResult fetchComments(int dandanAnimeId, int episode);
    DanmakuResult fetchCommentsByEpisodeId(const std::string& episodeId);

    // Pure JSON parsers (host-testable)
    static int parseDanDanBangumiIdJson(const std::string& jsonText, std::string* error = nullptr);
    static DanmakuResult parseCommentsJson(const std::string& jsonText);
    static bool parseSearchEpisodesJson(const std::string& jsonText,
                                        std::vector<DanDanAnime>& out,
                                        std::string* error = nullptr);
    static bool parseSearchAnimeJson(const std::string& jsonText,
                                     std::vector<DanDanAnime>& out,
                                     std::string* error = nullptr);
    static bool parseBangumiEpisodesJson(const std::string& jsonText,
                                         std::vector<DanDanEpisode>& out,
                                         std::string* error = nullptr);

private:
    IHttpClient& http_;
    std::string baseUrl_ = "https://api.dandanplay.net";
    std::string appId_;
    std::string appKey_;
    void applyAuth(HttpRequest& req, const std::string& path);
};

}  // namespace kazumi
