#include "view/video_view.hpp"

#include "view/mpv_core.hpp"

namespace kazumi {

VideoView::VideoView() {
    this->setFocusable(false);
}

void VideoView::draw(NVGcontext* vg, float x, float y, float width, float height,
                     brls::Style /*style*/, brls::FrameContext* /*ctx*/) {
    auto& mpv = MpvCore::instance();
    mpv.renderFrame();
    if (brightness_ < 0.999f) {
        float alpha = 1.0f - brightness_;
        if (alpha < 0.0f) alpha = 0.0f;
        if (alpha > 0.8f) alpha = 0.8f;
        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, static_cast<unsigned char>(alpha * 255.0f)));
        nvgFill(vg);
    }
    const auto st = mpv.stats();
    danmaku_.draw(vg, x, y, width, height, st.timePos, st.paused, danmakuBottomInset_,
                  danmakuDimmed_ ? 0.55f : 1.0f, danmakuTopInset_);
}

void VideoView::setBrightness(float brightness) {
    if (brightness < 0.2f) brightness = 0.2f;
    if (brightness > 1.0f) brightness = 1.0f;
    brightness_ = brightness;
}

}  // namespace kazumi
