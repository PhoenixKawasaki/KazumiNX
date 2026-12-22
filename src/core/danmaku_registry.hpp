#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/danmaku.hpp"
#include "core/danmaku_source.hpp"

namespace kazumi {

// 弹幕源注册表：每个源按 bgmId 映射 → 关键词搜索 → 拉取弹幕 独立尝试。
// 自动模式合并所有可用源并按 (时间,类型,颜色,文本) 去重；优先源模式按顺序
// 尝试并在第一个非空源处返回。全部失败时汇总各源错误。
class DanmakuSourceRegistry {
public:
    static DanmakuSourceRegistry& instance();

    void addSource(std::shared_ptr<IDanmakuSource> source);

    struct LoadResult {
        std::string sourceName;   // 成功源名；全失败时 "无匹配"
        std::string sourceError;  // 全失败时的错误汇总
        DanmakuResult result;

        [[nodiscard]] bool ok() const { return result.ok() && !result.entries.empty(); }
    };

    // 优先源编排（host 可测）：遍历 sources，每源先 bgmId 映射、后关键词搜索，
    // 取首个非空弹幕；全部失败返回 "无匹配" + 各源错误汇总。
    static LoadResult loadWith(const std::vector<std::shared_ptr<IDanmakuSource>>& sources,
                               int bgmSubjectId, int episode, const std::string& subjectName);
    // 合并编排（自动模式）：所有给出非空弹幕的源都参与，统一按时间排序并去重。
    static LoadResult mergeWith(const std::vector<std::shared_ptr<IDanmakuSource>>& sources,
                                int bgmSubjectId, int episode, const std::string& subjectName);
    static LoadResult loadModeWith(const std::vector<std::shared_ptr<IDanmakuSource>>& sources,
                                   int bgmSubjectId, int episode,
                                   const std::string& subjectName, int sourceMode);
    static std::vector<std::shared_ptr<IDanmakuSource>> orderForMode(
        const std::vector<std::shared_ptr<IDanmakuSource>>& sources, int sourceMode);

    LoadResult load(int bgmSubjectId, int episode, const std::string& subjectName);
    // mode: 0 = automatic merge (all usable sources, dedup), 1 = prefer primary,
    // 2 = prefer mirror. Preferred modes still fall back to the other source.
    LoadResult load(int bgmSubjectId, int episode, const std::string& subjectName,
                    int sourceMode);

private:
    DanmakuSourceRegistry();  // 统一在此注册内置源
    std::vector<std::shared_ptr<IDanmakuSource>> sources_;
};

}  // namespace kazumi
