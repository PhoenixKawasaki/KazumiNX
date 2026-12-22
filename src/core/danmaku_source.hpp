#pragma once

#include <string>

#include "core/danmaku.hpp"

namespace kazumi {

// 弹幕匹配结果：episodeId 为源内可直接取弹幕的集 ID。
struct DanmakuMatch {
    std::string episodeId;
    std::string animeTitle;
    std::string episodeTitle;
};

// 弹幕源接口。注册进 DanmakuSourceRegistry 后按注册顺序参与匹配；
// 新增第二源（如本地 XML、樱花弹幕）只需实现本接口并 registerSource。
class IDanmakuSource {
public:
    virtual ~IDanmakuSource() = default;

    virtual const char* name() const = 0;

    // 通过 Bangumi subject ID 匹配（bgmSubjectId>0 时优先尝试）
    virtual bool matchByBgmId(int bgmSubjectId, int episode, DanmakuMatch& out,
                              std::string* error) = 0;

    // 通过番剧名 + 集数搜索匹配（bgmId 映射失败的兜底）
    virtual bool searchByTitle(const std::string& subjectName, int episode,
                               DanmakuMatch& out, std::string* error) = 0;

    // 按 match.episodeId 拉取弹幕
    virtual DanmakuResult fetchComments(const DanmakuMatch& match, std::string* error) = 0;
};

}  // namespace kazumi
