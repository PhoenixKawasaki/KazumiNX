#pragma once

#include <nanovg.h>

#include <cstddef>
#include <mutex>
#include <vector>

#include "core/danmaku.hpp"

namespace kazumi {

// Lightweight NanoVG danmaku renderer inspired by wiliwili's DanmakuCore.
// Directly consumes core::DanmakuEntry sorted by timestamp.
class DanmakuOverlay {
public:
    void setEntries(std::vector<DanmakuEntry> entries);
    void clear();

    void setEnabled(bool enabled) { enabled_ = enabled; }
    [[nodiscard]] bool enabled() const { return enabled_; }
    void setOpacity(float opacity);
    [[nodiscard]] float opacity() const { return opacity_; }
    void setSpeedScale(float scale);
    [[nodiscard]] float speedScale() const { return speedScale_; }
    void setFontScale(float scale);
    [[nodiscard]] float fontScale() const { return fontScale_; }
    void setAreaRatio(float ratio);
    [[nodiscard]] float areaRatio() const { return areaRatio_; }
    [[nodiscard]] size_t totalCount() const;

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              double videoTimeSec, bool paused, float bottomInset = 0.0f,
              float alphaScale = 1.0f, float topInset = 0.0f);

private:
    struct ActiveItem {
        DanmakuEntry entry;
        int track = 0;
        float textWidth = 0.0f;
        bool hasColorEmoji = false;
        double startTime = 0.0;
        double duration = 8.0;
    };

    void resetCursorForTime(double videoTimeSec);

    mutable std::mutex mutex_;
    std::vector<DanmakuEntry> entries_;
    std::vector<ActiveItem> active_;
    size_t nextIndex_ = 0;
    double lastTime_ = -1.0;
    bool enabled_ = true;
    float opacity_ = 1.0f;
    float speedScale_ = 1.0f;
    float fontScale_ = 1.0f;
    float areaRatio_ = 0.75f;
};

}  // namespace kazumi
