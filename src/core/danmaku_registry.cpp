#include "core/danmaku_registry.hpp"
#include "core/chinese_conversion.hpp"
#include "core/danmaku_text.hpp"
#include "core/i18n.hpp"

#include <algorithm>
#include <cstdio>
#include <thread>
#include <unordered_set>

#ifdef KAZUMINX_HAS_HTTP
#include "core/animeko_danmaku_source.hpp"
#include "core/dandanplay_source.hpp"
#endif

namespace kazumi {
namespace {

std::string mergeEntryKey(const DanmakuEntry& e) {
    char timeBuf[40];
    std::snprintf(timeBuf, sizeof(timeBuf), "%.2f", e.time);
    std::string key = timeBuf;
    key.push_back('|');
    key += std::to_string(e.type);
    key.push_back('|');
    key += std::to_string(e.colorRgb);
    key.push_back('|');
    key += e.message;
    return key;
}

void normalizeEntries(DanmakuResult& result) {
    const UiLanguage language = uiLanguage();
    for (auto it = result.entries.begin(); it != result.entries.end();) {
        std::string message = it->message;
        if (language == UiLanguage::English) {
            // English mode never mixes Chinese/Japanese comments into the
            // English presentation. Only already-English entries are kept;
            // this is a filter, not a claim that a dedicated English pool
            // exists for every title.
            message = sanitizeDanmakuText(message);
            if (!looksLikeEnglishText(message)) {
                it = result.entries.erase(it);
                continue;
            }
        } else {
            message = sanitizeDanmakuText(language == UiLanguage::ZhHant
                                              ? toTraditionalChinese(message)
                                              : toSimplifiedChinese(message));
        }
        if (message.empty()) {
            it = result.entries.erase(it);
        } else {
            it->message = std::move(message);
            ++it;
        }
    }
}

DanmakuSourceRegistry::LoadResult loadOne(const std::shared_ptr<IDanmakuSource>& src,
                                          int bgmSubjectId, int episode,
                                          const std::string& subjectName) {
    DanmakuSourceRegistry::LoadResult res;
    res.sourceName = "无匹配";
    std::string srcErr;
    auto note = [&srcErr](const std::string& e) {
        if (!srcErr.empty()) srcErr += " | ";
        srcErr += e.empty() ? "no match" : e;
    };
    DanmakuMatch match;
    std::string err;

    if (bgmSubjectId > 0) {
        if (src->matchByBgmId(bgmSubjectId, episode, match, &err)) {
            DanmakuResult r = src->fetchComments(match, &err);
            if (r.ok() && !r.entries.empty()) {
                res.sourceName = src->name();
                normalizeEntries(r);
                if (r.entries.empty()) {
                    note("only unsupported glyphs");
                    return res;
                }
                res.result = std::move(r);
                return res;
            }
            note(r.ok() ? "no comments" : err);
        } else {
            note(err);
        }
    }

    if (!subjectName.empty()) {
        if (src->searchByTitle(subjectName, episode, match, &err)) {
            DanmakuResult r = src->fetchComments(match, &err);
            if (r.ok() && !r.entries.empty()) {
                res.sourceName = src->name();
                normalizeEntries(r);
                if (r.entries.empty()) {
                    note("only unsupported glyphs");
                    return res;
                }
                res.result = std::move(r);
                return res;
            }
            note(r.ok() ? "no comments" : err);
        } else {
            note(err);
        }
    }

    res.sourceError = std::string(src->name()) + ": " + (srcErr.empty() ? "no match" : srcErr);
    return res;
}

}  // namespace

DanmakuSourceRegistry& DanmakuSourceRegistry::instance() {
    static DanmakuSourceRegistry inst;
    return inst;
}

DanmakuSourceRegistry::DanmakuSourceRegistry() {
    // 内置源按优先级注册；第二源在此追加 registerSource(...) 即可
#ifdef KAZUMINX_HAS_HTTP
    addSource(std::make_shared<DandanplaySource>());
    addSource(std::make_shared<DandanplayMirrorSource>());
    // Animeko 官方公开读接口（无需账号）：Ani 官方弹幕池 + 服务端聚合池。
    // 放在最后以保持 mode 1/2 的旧下标语义（优先弹弹play / 优先中转源）。
    addSource(std::make_shared<AnimekoDanmakuSource>());
#endif
}

void DanmakuSourceRegistry::addSource(std::shared_ptr<IDanmakuSource> source) {
    if (source) sources_.push_back(std::move(source));
}

DanmakuSourceRegistry::LoadResult DanmakuSourceRegistry::loadWith(
    const std::vector<std::shared_ptr<IDanmakuSource>>& sources, int bgmSubjectId,
    int episode, const std::string& subjectName) {
    LoadResult res;
    res.sourceName = "无匹配";

    for (const auto& src : sources) {
        LoadResult one = loadOne(src, bgmSubjectId, episode, subjectName);
        if (one.ok()) return one;
        if (!res.sourceError.empty()) res.sourceError += " | ";
        res.sourceError += one.sourceError;
    }

    if (res.sourceError.empty()) res.sourceError = "no danmaku source registered";
    return res;
}

DanmakuSourceRegistry::LoadResult DanmakuSourceRegistry::mergeWith(
    const std::vector<std::shared_ptr<IDanmakuSource>>& sources, int bgmSubjectId,
    int episode, const std::string& subjectName) {
    LoadResult res;
    res.sourceName = "无匹配";
    std::string names;
    std::unordered_set<std::string> seen;
    size_t loadedSources = 0;
    std::vector<LoadResult> outcomes(sources.size());
#ifdef KAZUMINX_HAS_HTTP
    // Real providers hit independent HTTP endpoints (roughly 3-6s each). Run
    // them concurrently; otherwise first danmaku waits for the sum (10-16s).
    std::vector<std::thread> workers;
    workers.reserve(sources.size());
    for (size_t i = 0; i < sources.size(); ++i) {
        workers.emplace_back([&, i]() {
            outcomes[i] = loadOne(sources[i], bgmSubjectId, episode, subjectName);
        });
    }
    for (auto& worker : workers) worker.join();
#else
    for (size_t i = 0; i < sources.size(); ++i) {
        outcomes[i] = loadOne(sources[i], bgmSubjectId, episode, subjectName);
    }
#endif
    for (size_t i = 0; i < sources.size(); ++i) {
        const auto& src = sources[i];
        LoadResult one = std::move(outcomes[i]);
        if (!one.ok()) {
            if (!res.sourceError.empty()) res.sourceError += " | ";
            res.sourceError += one.sourceError;
            continue;
        }
        ++loadedSources;
        if (!names.empty()) names += "+";
        names += src->name();
        for (auto& entry : one.result.entries) {
            if (!seen.insert(mergeEntryKey(entry)).second) continue;
            res.result.entries.push_back(std::move(entry));
        }
    }
    if (!res.result.entries.empty()) {
        res.result.error.clear();
        res.sourceName = loadedSources > 1 ? ("合并·" + names) : names;
        std::stable_sort(res.result.entries.begin(), res.result.entries.end(),
                         [](const DanmakuEntry& a, const DanmakuEntry& b) {
                             return a.time < b.time;
                         });
        return res;
    }
    if (res.sourceError.empty()) res.sourceError = "no danmaku source registered";
    return res;
}

DanmakuSourceRegistry::LoadResult DanmakuSourceRegistry::loadModeWith(
    const std::vector<std::shared_ptr<IDanmakuSource>>& sources, int bgmSubjectId,
    int episode, const std::string& subjectName, int sourceMode) {
    if (sourceMode == 0) {
        return mergeWith(sources, bgmSubjectId, episode, subjectName);
    }
    return loadWith(orderForMode(sources, sourceMode), bgmSubjectId, episode, subjectName);
}

DanmakuSourceRegistry::LoadResult DanmakuSourceRegistry::load(int bgmSubjectId,
                                                              int episode,
                                                              const std::string& subjectName) {
    return mergeWith(sources_, bgmSubjectId, episode, subjectName);
}

DanmakuSourceRegistry::LoadResult DanmakuSourceRegistry::load(
    int bgmSubjectId, int episode, const std::string& subjectName, int sourceMode) {
    return loadModeWith(sources_, bgmSubjectId, episode, subjectName, sourceMode);
}

std::vector<std::shared_ptr<IDanmakuSource>> DanmakuSourceRegistry::orderForMode(
    const std::vector<std::shared_ptr<IDanmakuSource>>& sources, int sourceMode) {
    if (sourceMode < 1 || sourceMode > static_cast<int>(sources.size())) return sources;
    std::vector<std::shared_ptr<IDanmakuSource>> ordered;
    ordered.reserve(sources.size());
    ordered.push_back(sources[static_cast<size_t>(sourceMode - 1)]);
    for (size_t i = 0; i < sources.size(); ++i) {
        if (i != static_cast<size_t>(sourceMode - 1)) ordered.push_back(sources[i]);
    }
    return ordered;
}

}  // namespace kazumi
