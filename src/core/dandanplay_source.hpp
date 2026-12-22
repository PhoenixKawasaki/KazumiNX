#pragma once

#include "core/danmaku.hpp"
#include "core/danmaku_source.hpp"
#include "core/curl_http.hpp"

namespace kazumi {

// 弹弹play（dandanplay.net）弹幕源：
// - bgmId 映射：/api/v2/bangumi/bgmtv/{id}
// - 关键词兜底：/api/v2/search/episodes?anime={名}
// - 凭证：sdmc:/switch/KazumiNX/dandanplay.txt（第 1 行 AppId，第 2 行 AppKey；
//   发布包不含密钥，匿名请求允许但部分端点可能 401/403）
class DandanplaySource : public IDanmakuSource {
public:
    DandanplaySource();

    const char* name() const override { return "弹弹play"; }

    bool matchByBgmId(int bgmSubjectId, int episode, DanmakuMatch& out,
                      std::string* error) override;

    bool searchByTitle(const std::string& subjectName, int episode, DanmakuMatch& out,
                       std::string* error) override;

    DanmakuResult fetchComments(const DanmakuMatch& match, std::string* error) override;

private:
    CurlHttpClient http_;
    DanmakuApi api_;
};

// 公共弹幕中转（danmu_api 兼容服务）兜底源：
// 官方 api.dandanplay.net 无凭证会 403，且部分网络不可达；中转源无需密钥，
// 使用 /api/v2/search/anime -> /api/v2/bangumi/{id} -> /api/v2/comment/{episodeId}。
// 默认地址 https://danmaku-api.152468.xyz，可用 SD 卡 danmaku_api.txt 覆盖。
class DandanplayMirrorSource : public IDanmakuSource {
public:
    DandanplayMirrorSource();

    const char* name() const override { return "弹弹play中转"; }

    bool matchByBgmId(int bgmSubjectId, int episode, DanmakuMatch& out,
                      std::string* error) override;

    bool searchByTitle(const std::string& subjectName, int episode, DanmakuMatch& out,
                       std::string* error) override;

    DanmakuResult fetchComments(const DanmakuMatch& match, std::string* error) override;

private:
    CurlHttpClient http_;
    DanmakuApi api_;
};

}  // namespace kazumi
