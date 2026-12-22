#pragma once

#include <borealis.hpp>

#include "view/danmaku_overlay.hpp"

namespace kazumi {

class VideoView : public brls::View {
public:
    VideoView();
    ~VideoView() override = default;

    DanmakuOverlay& danmaku() { return danmaku_; }

    void setDanmakuBottomInset(float inset) { danmakuBottomInset_ = inset; }
    void setDanmakuTopInset(float inset) { danmakuTopInset_ = inset; }
    void setDanmakuDimmed(bool dimmed) { danmakuDimmed_ = dimmed; }
    void setBrightness(float brightness);
    [[nodiscard]] float brightness() const { return brightness_; }

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style style, brls::FrameContext* ctx) override;

    bool isTranslucent() override { return true; }

private:
    DanmakuOverlay danmaku_;
    float danmakuBottomInset_ = 0.0f;
    float danmakuTopInset_ = 0.0f;
    bool danmakuDimmed_ = false;
    float brightness_ = 1.0f;
};

}  // namespace kazumi
