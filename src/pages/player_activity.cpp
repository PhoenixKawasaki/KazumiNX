#include "pages/player_activity.hpp"
#include "core/player_math.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#if defined(__SWITCH__)
#include <switch.h>
#endif

#include "core/danmaku.hpp"
#include "core/danmaku_registry.hpp"
#include "core/store.hpp"
#include "core/worker.hpp"
#include "view/mpv_core.hpp"
#include "view/theme.hpp"
#include "view/video_view.hpp"
#include "view/localized_label.hpp"

namespace kazumi {
namespace {

void setMediaPlaybackActive(bool active) {
#if defined(__SWITCH__)
    const Result rc = appletSetMediaPlaybackState(active);
    brls::Logger::info("Media playback state {} rc={:#x}", active ? "on" : "off",
                       static_cast<unsigned int>(rc));
    if (R_FAILED(rc)) {
        brls::Logger::warning("Media playback idle suppression failed: {:#x}",
                              static_cast<unsigned int>(rc));
        if (active) brls::Logger::info("Media idle keepalive fallback enabled");
    }
#else
    (void)active;
#endif
}

void reportUserActiveForVideo() {
#if defined(__SWITCH__)
    const Result rc = appletReportUserIsActive();
    brls::Logger::info("Media idle keepalive rc={:#x}", static_cast<unsigned int>(rc));
    (void)rc;
#endif
}

constexpr const char* kPlayerHint =
    "A 暂停 · X 弹幕 · Y OSD · L/R ±5秒 · ←/→ 长按拖动 · L3 透明度 · R3 静音 · + 弹幕速度 · − 弹幕字号 · ↑/↓ 音量 · B 返回";
constexpr float kDanmakuOsdBottomInset = 142.0f;
constexpr float kDanmakuOsdTopInset = 92.0f;
constexpr float kProgressHandleSize = 36.0f;
constexpr float kProgressHandleActiveSize = 40.0f;
constexpr float kProgressHitHeight = 44.0f;
constexpr double kSeekNoticeMs = 1500.0;

// Touch-only long press: after 550ms of a steady finger, activate temporary
// 2x playback; releasing restores the previous speed. Moving >20px cancels.
class TouchLongPressGesture : public brls::GestureRecognizer {
public:
    TouchLongPressGesture(std::function<void()> onStart, std::function<void()> onEnd)
        : onStart_(std::move(onStart)), onEnd_(std::move(onEnd)) {}
    brls::GestureState recognitionLoop(brls::TouchState touch, brls::MouseState, brls::View*,
                                       brls::Sound*) override {
        if (touch.phase == brls::TouchPhase::START) {
            down_ = touch.position;
            startedAt_ = std::chrono::steady_clock::now();
            triggered_ = false;
            state = brls::GestureState::UNSURE;
            return state;
        }
        if (touch.phase == brls::TouchPhase::STAY) {
            if (triggered_) {
                state = brls::GestureState::STAY;
                return state;
            }
            if (std::fabs(touch.position.x - down_.x) > 20.0f ||
                std::fabs(touch.position.y - down_.y) > 20.0f) {
                state = brls::GestureState::FAILED;
                return state;
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startedAt_);
            if (elapsed.count() >= 550) {
                triggered_ = true;
                state = brls::GestureState::START;
                if (onStart_) onStart_();
                return state;
            }
            state = brls::GestureState::UNSURE;
            return state;
        }
        if (triggered_) {
            triggered_ = false;
            state = brls::GestureState::END;
            if (onEnd_) onEnd_();
            return state;
        }
        state = brls::GestureState::FAILED;
        return state;
    }
private:
    std::function<void()> onStart_;
    std::function<void()> onEnd_;
    brls::Point down_{};
    std::chrono::steady_clock::time_point startedAt_;
    bool triggered_ = false;
};

std::string fmtTime(double sec) {
    if (sec < 0.0) sec = 0.0;
    const int s = static_cast<int>(sec);
    char buf[32];
    if (s >= 3600) {
        std::snprintf(buf, sizeof(buf), "%d:%02d:%02d", s / 3600, (s % 3600) / 60, s % 60);
    } else {
        std::snprintf(buf, sizeof(buf), "%02d:%02d", s / 60, s % 60);
    }
    return buf;
}

std::string fmtTransferRate(double bytesPerSecond) {
    if (!(bytesPerSecond > 0.0)) return "测速中…";
    char buf[32];
    if (bytesPerSecond >= 1024.0 * 1024.0) {
        std::snprintf(buf, sizeof(buf), "%.1f MB/s", bytesPerSecond / (1024.0 * 1024.0));
    } else if (bytesPerSecond >= 1024.0) {
        std::snprintf(buf, sizeof(buf), "%.0f KB/s", bytesPerSecond / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%.0f B/s", bytesPerSecond);
    }
    return buf;
}

std::string fmtSeekRange(double from, double target, bool backward) {
    // Keep the arrow pointing in the actual travel direction. Backward seeks
    // read as target ← origin so the glyph always points left on rewind.
    if (backward) return fmtTime(target) + "  ←  " + fmtTime(from);
    return fmtTime(from) + "  →  " + fmtTime(target);
}

bool needsLoadingOsd(const PlayerStats& st, bool playbackStarted) {
    return !st.eof && (!playbackStarted || st.pausedForCache);
}

std::vector<DanmakuEntry> makeDemoDanmaku() {
    return {
        {1.0, 5, 0x00E5FF, "KazumiNX NanoVG 弹幕引擎已就绪 (按 X 开关)", "demo"},
        {2.5, 1, 0xFFFFFF, "deko3d + nvtegra 硬解 + 弹弹play 弹幕融合骨架", "demo"},
        {4.5, 1, 0xFFD54F, "A 暂停 / L,R 快退快进 / X 弹幕 / Y OSD / B 返回", "demo"},
        {6.5, 4, 0x80CBC4, "底部固定弹幕测试 (4s)", "demo"},
        {8.5, 1, 0xFF8A80, "KazumiNX 真机 1080p60 弹幕叠层测试", "demo"},
        {11.0, 1, 0xB9F6CA, "60fps NanoVG 滚动弹幕流畅度验证", "demo"},
    };
}

}  // namespace

PlayerActivity::PlayerActivity(PlayRequest req)
    : req_(std::move(req)), lastPositionSec_(req_.startPositionSec) {
    brls::suppressAnalogStickNavigation = true;
}

PlayerActivity::~PlayerActivity() {
    brls::Logger::info("Player closing subject={} ep={}", req_.bgmSubjectId, req_.episode);
    setMediaPlaybackActive(false);
    brls::suppressAnalogStickNavigation = false;
    *alive_ = false;
    saveProgress();
    osdTimer_.stop();
    seekDragTimer_.stop();
    MpvCore::instance().setFrameCallback(nullptr);
    MpvCore::instance().stop();
    brls::Logger::info("Player closed");
}

brls::View* PlayerActivity::createContentView() {
    auto* root = new brls::Box();
    root->setId("player-root");
    root->setAxis(brls::Axis::COLUMN);
    root->setWidthPercentage(100);
    root->setHeightPercentage(100);
    root->setFocusable(true);
    root->setHideHighlightBackground(true);
    root->setHideHighlightBorder(true);
    root->setHideClickAnimation(true);

    videoView_ = new VideoView();
    videoView_->setPositionType(brls::PositionType::ABSOLUTE);
    videoView_->setPositionTop(0);
    videoView_->setPositionLeft(0);
    videoView_->setWidthPercentage(100);
    videoView_->setHeightPercentage(100);
    root->addView(videoView_);

    osdBox_ = new brls::Box();
    osdBox_->setAxis(brls::Axis::COLUMN);
    osdBox_->setPositionType(brls::PositionType::ABSOLUTE);
    osdBox_->setPositionTop(0);
    osdBox_->setPositionLeft(0);
    osdBox_->setWidthPercentage(100);
    osdBox_->setPadding(16, 24, 16, 24);
    osdBox_->setBackgroundColor(nvgRGBA(12, 16, 24, 175));

    titleLabel_ = new LocalizedLabel();
    titleLabel_->setFontSize(22);
    titleLabel_->setTextColor(nvgRGB(245, 248, 255));
    titleLabel_->setText(req_.title.empty() ? "KazumiNX Player" : req_.title);
    osdBox_->addView(titleLabel_);

    statsLabel_ = new LocalizedLabel();
    statsLabel_->setFontSize(16);
    statsLabel_->setLineHeight(1.25f);
    statsLabel_->setMarginTop(3);
    statsLabel_->setTextColor(nvgRGB(180, 200, 220));
    statsLabel_->setText("初始化 mpv (deko3d)...");
    osdBox_->addView(statsLabel_);

    root->addView(osdBox_);

    // Prominent transient seek feedback, independent from the status line so
    // buffering speed can remain readable while the user skips around.
    auto* seekOverlay = new brls::Box(brls::Axis::ROW);
    seekOverlay->setPositionType(brls::PositionType::ABSOLUTE);
    seekOverlay->setPositionTop(0);
    seekOverlay->setPositionLeft(0);
    seekOverlay->setWidthPercentage(100);
    seekOverlay->setHeightPercentage(100);
    seekOverlay->setAlignItems(brls::AlignItems::CENTER);
    seekOverlay->setJustifyContent(brls::JustifyContent::CENTER);
    seekNoticeBox_ = new brls::Box(brls::Axis::COLUMN);
    seekNoticeBox_->setAlignItems(brls::AlignItems::CENTER);
    seekNoticeBox_->setPadding(8, 19, 8, 19);
    seekNoticeBox_->setCornerRadius(0.0f);
    // Same translucent navy opacity as the normal player OSD, with a neutral
    // hairline instead of the theme accent.
    seekNoticeBox_->setBackgroundColor(nvgRGBA(12, 16, 24, 175));
    seekNoticeBox_->setBorderColor(nvgRGBA(200, 214, 230, 64));
    seekNoticeBox_->setBorderThickness(1);
    seekNoticeBox_->setVisibility(brls::Visibility::GONE);
    seekNoticeTitleLabel_ = new LocalizedLabel();
    seekNoticeTitleLabel_->setFontSize(22);
    seekNoticeTitleLabel_->setLineHeight(1.20f);
    seekNoticeTitleLabel_->setTextColor(nvgRGB(248, 250, 255));
    seekNoticeBox_->addView(seekNoticeTitleLabel_);
    seekNoticeDetailLabel_ = new LocalizedLabel();
    seekNoticeDetailLabel_->setFontSize(14);
    seekNoticeDetailLabel_->setLineHeight(1.20f);
    seekNoticeDetailLabel_->setMarginTop(2);
    seekNoticeDetailLabel_->setTextColor(nvgRGB(180, 200, 220));
    seekNoticeBox_->addView(seekNoticeDetailLabel_);
    seekOverlay->addView(seekNoticeBox_);
    root->addView(seekOverlay);

    // Buffering OSD in the style of the XVideos web player: the whole square is
    // the progress bar. The completed lower part uses a denser neutral fill,
    // while the pending upper part keeps the lighter base opacity.
    auto* bufferingOverlay = new brls::Box(brls::Axis::ROW);
    bufferingOverlay->setPositionType(brls::PositionType::ABSOLUTE);
    bufferingOverlay->setPositionTop(0);
    bufferingOverlay->setPositionLeft(0);
    bufferingOverlay->setWidthPercentage(100);
    bufferingOverlay->setHeightPercentage(100);
    bufferingOverlay->setAlignItems(brls::AlignItems::CENTER);
    bufferingOverlay->setJustifyContent(brls::JustifyContent::CENTER);
    bufferingOverlay->setFocusable(false);
    bufferingPopup_ = new brls::Box(brls::Axis::COLUMN);
    bufferingPopup_->setId("player-buffering-popup");
    bufferingPopup_->setWidth(134.4f);
    bufferingPopup_->setHeight(134.4f);
    bufferingPopup_->setCornerRadius(0.0f);
    bufferingPopup_->setBackgroundColor(nvgRGBA(12, 16, 24, 80));
    bufferingPopup_->setBorderColor(nvgRGBA(200, 214, 230, 64));
    bufferingPopup_->setBorderThickness(1.0f);
    bufferingPopup_->setFocusable(false);
    bufferingFill_ = new brls::Box();
    bufferingFill_->setId("player-buffering-fill");
    bufferingFill_->setPositionType(brls::PositionType::ABSOLUTE);
    bufferingFill_->setPositionLeft(0);
    bufferingFill_->setPositionBottom(0);
    bufferingFill_->setWidthPercentage(100);
    bufferingFill_->setHeightPercentage(0);
    bufferingFill_->setBackgroundColor(nvgRGBA(12, 16, 24, 200));
    bufferingFill_->setFocusable(false);
    bufferingPopup_->addView(bufferingFill_);

    auto* bufferingLabels = new brls::Box(brls::Axis::COLUMN);
    bufferingLabels->setPositionType(brls::PositionType::ABSOLUTE);
    bufferingLabels->setPositionTop(0);
    bufferingLabels->setPositionLeft(0);
    bufferingLabels->setWidthPercentage(100);
    bufferingLabels->setHeightPercentage(100);
    bufferingLabels->setAlignItems(brls::AlignItems::CENTER);
    bufferingLabels->setJustifyContent(brls::JustifyContent::CENTER);
    bufferingLabels->setFocusable(false);
    bufferingTitleLabel_ = new LocalizedLabel();
    bufferingTitleLabel_->setFontSize(26);
    bufferingTitleLabel_->setLineHeight(1.05f);
    bufferingTitleLabel_->setTextColor(nvgRGB(248, 250, 255));
    bufferingTitleLabel_->setText("0%");
    bufferingLabels->addView(bufferingTitleLabel_);
    bufferingDetailLabel_ = new LocalizedLabel();
    bufferingDetailLabel_->setFontSize(12);
    bufferingDetailLabel_->setLineHeight(1.2f);
    bufferingDetailLabel_->setMarginTop(2);
    bufferingDetailLabel_->setTextColor(nvgRGB(200, 214, 230));
    bufferingDetailLabel_->setText("测速中…");
    bufferingLabels->addView(bufferingDetailLabel_);
    bufferingPopup_->addView(bufferingLabels);
    bufferingPopup_->setVisibility(brls::Visibility::GONE);
    bufferingOverlay->addView(bufferingPopup_);
    root->addView(bufferingOverlay);

    buildBottomOsd(root);
    setOsdShown(true);
    return root;
}

void PlayerActivity::buildBottomOsd(brls::Box* root) {
    bottomBox_ = new brls::Box();
    bottomBox_->setAxis(brls::Axis::COLUMN);
    bottomBox_->setPositionType(brls::PositionType::ABSOLUTE);
    bottomBox_->setPositionLeft(0);
    bottomBox_->setPositionBottom(0);
    bottomBox_->setWidthPercentage(100);

    // 实际的底部面板：只有这一条是深色底，避免整屏变暗
    auto* panel = new brls::Box();
    panel->setAxis(brls::Axis::COLUMN);
    panel->setWidthPercentage(100);
    panel->setPadding(10, 24, 10, 24);
    panel->setBackgroundColor(nvgRGBA(12, 16, 24, 175));

    // 顶部行：暂停徽标（左） + 时间标签（右对齐）
    auto* statusRow = new brls::Box();
    statusRow->setAxis(brls::Axis::ROW);
    statusRow->setAlignItems(brls::AlignItems::CENTER);
    statusRow->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
    statusRow->setMarginBottom(4);

    pauseBadge_ = new LocalizedLabel();
    pauseBadge_->setFontSize(16);
    pauseBadge_->setLineHeight(1.25f);
    pauseBadge_->setTextColor(nvgRGB(255, 213, 79));
    pauseBadge_->setText("▶‖ 已暂停");
    pauseBadge_->setVisibility(brls::Visibility::GONE);
    statusRow->addView(pauseBadge_);

    timeLabel_ = new LocalizedLabel();
    timeLabel_->setFontSize(16);
    timeLabel_->setLineHeight(1.25f);
    timeLabel_->setTextColor(nvgRGB(220, 230, 245));
    timeLabel_->setText("00:00 / 00:00");
    statusRow->addView(timeLabel_);
    panel->addView(statusRow);

    // 进度条：背景 + 已缓冲 + 已播放 三层，缓冲/播放两层绝对定位叠加在背景上
    barBg_ = new brls::Box();
    barBg_->setHeight(6);
    barBg_->setWidthPercentage(100);
    barBg_->setCornerRadius(0.0f);
    barBg_->setBackgroundColor(nvgRGBA(255, 255, 255, 55));

    barCache_ = new brls::Box();
    barCache_->setPositionType(brls::PositionType::ABSOLUTE);
    barCache_->setPositionTop(0);
    barCache_->setPositionLeft(0);
    barCache_->setHeight(6);
    barCache_->setWidthPercentage(0);
    barCache_->setCornerRadius(0.0f);
    barCache_->setBackgroundColor(nvgRGBA(255, 255, 255, 90));

    barFill_ = new brls::Box();
    barFill_->setPositionType(brls::PositionType::ABSOLUTE);
    barFill_->setPositionTop(0);
    barFill_->setPositionLeft(0);
    barFill_->setHeight(6);
    barFill_->setWidthPercentage(0);
    barFill_->setCornerRadius(0.0f);
    barFill_->setBackgroundColor(accentColor());

    barTrack_ = new brls::Box();
    barTrack_->setHeight(6);
    barTrack_->setWidthPercentage(100);
    barTrack_->addView(barBg_);
    barTrack_->addView(barCache_);
    barTrack_->addView(barFill_);

    // 44px tall touch hit container around the 6px visual bar so finger tap/drag
    // seeking is actually usable on the 720p Switch touchscreen.
    barHitBox_ = new brls::Box();
    barHitBox_->setAxis(brls::Axis::COLUMN);
    barHitBox_->setJustifyContent(brls::JustifyContent::CENTER);
    barHitBox_->setHeight(kProgressHitHeight);
    barHitBox_->setWidthPercentage(100);
    barHitBox_->addView(barTrack_);

    // 小N的头是可见的滑块手柄；实际可拖拽热区仍是整条 barHitBox。
    // PNG 为透明圆形头像（带亮边和轻微暗影），在亮/暗画面上都清晰。
    progressHandle_ = new brls::Image();
    progressHandle_->setImageFromRes("player/n_head_handle.png");
    progressHandle_->setScalingType(brls::ImageScalingType::FIT);
    progressHandle_->setPositionType(brls::PositionType::ABSOLUTE);
    progressHandle_->setWidth(kProgressHandleSize);
    progressHandle_->setHeight(kProgressHandleSize);
    progressHandle_->setPositionTop((kProgressHitHeight - kProgressHandleSize) * 0.5f);
    progressHandle_->setPositionLeft(-kProgressHandleSize * 0.5f);
    progressHandle_->setVisibility(brls::Visibility::GONE);
    barHitBox_->addView(progressHandle_);
    panel->addView(barHitBox_);

    hintLabel_ = new LocalizedLabel();
    hintLabel_->setFontSize(16);
    hintLabel_->setLineHeight(1.25f);
    hintLabel_->setMarginTop(2);
    hintLabel_->setSingleLine(true);
    hintLabel_->setTextColor(nvgRGBA(150, 170, 195, 220));
    hintLabel_->setText(kPlayerHint);
    panel->addView(hintLabel_);

    bottomBox_->addView(panel);
    root->addView(bottomBox_);
}

double PlayerActivity::nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void PlayerActivity::setOsdShown(bool shown) {
    osdShown_ = shown;
    const auto v = shown ? brls::Visibility::VISIBLE : brls::Visibility::GONE;
    if (osdBox_) osdBox_->setVisibility(v);
    if (bottomBox_) bottomBox_->setVisibility(v);
    if (seekNoticeBox_ && !shown) seekNoticeBox_->setVisibility(brls::Visibility::GONE);
    if (videoView_) {
        videoView_->setDanmakuBottomInset(shown ? kDanmakuOsdBottomInset : 0.0f);
        videoView_->setDanmakuTopInset(shown ? kDanmakuOsdTopInset : 0.0f);
        videoView_->setDanmakuDimmed(shown);
    }
}

void PlayerActivity::touchOsd() {
    lastInputMs_ = nowMs();
    if (osdVisible_ && !osdShown_) setOsdShown(true);
}

void PlayerActivity::showGestureNotice(const std::string& title, const std::string& detail,
                                       double ms) {
    if (seekNoticeBox_ && seekNoticeTitleLabel_ && seekNoticeDetailLabel_) {
        seekNoticeTitleLabel_->setText(title);
        seekNoticeDetailLabel_->setText(detail);
        seekNoticeUntilMs_ = nowMs() + ms;
    }
    touchOsd();
    updateOsd();
}

void PlayerActivity::seekRelativeWithOsd(double seconds) {
    const auto st = MpvCore::instance().stats();
    const double duration = st.duration > 0.0 ? st.duration : lastDurationSec_;
    const double now = nowMs();
    const double from = scrubbing_ || scrubHoldUntilMs_ > 0.0
                            ? scrubPreviewSec_
                            : (st.timePos > 0.0 ? st.timePos : lastPositionSec_);
    double target = from + seconds;
    if (target < 0.0) target = 0.0;
    if (duration > 0.0 && target > duration) target = duration;

    MpvCore::instance().seekBy(seconds);
    if (seekNoticeBox_ && seekNoticeTitleLabel_ && seekNoticeDetailLabel_) {
        char amount[24];
        std::snprintf(amount, sizeof(amount), "%.0f", seconds >= 0.0 ? seconds : -seconds);
        const std::string title = seconds >= 0.0
                                      ? uiFormat("快进 +{0} 秒", {amount})
                                      : uiFormat("后退 {0} 秒", {amount});
        const std::string detail = fmtSeekRange(from, target, seconds < 0.0);
        seekNoticeTitleLabel_->setText(title);
        seekNoticeDetailLabel_->setText(detail);
        seekNoticeUntilMs_ = now + kSeekNoticeMs;
    }
    scrubPreviewSec_ = target;
    scrubHoldUntilMs_ = now + kSeekNoticeMs;
    brls::Logger::info("Player OSD seek direction={} delta={:.0f}s from={:.1f} target={:.1f}",
                       seconds >= 0.0 ? "forward" : "back", seconds, from, target);
    touchOsd();
    updateOsd();
}

void PlayerActivity::seekAbsoluteWithOsd(double targetSec) {
    const auto st = MpvCore::instance().stats();
    const double duration = st.duration > 0.0 ? st.duration : lastDurationSec_;
    const double from = scrubbing_ || scrubHoldUntilMs_ > 0.0
                            ? scrubPreviewSec_
                            : (st.timePos > 0.0 ? st.timePos : lastPositionSec_);
    double target = targetSec;
    if (target < 0.0) target = 0.0;
    if (duration > 0.0 && target > duration) target = duration;
    MpvCore::instance().seekAbsolute(target);
    if (seekNoticeBox_ && seekNoticeTitleLabel_ && seekNoticeDetailLabel_) {
        const std::string title = uiText("定位到 ") + fmtTime(target);
        const std::string detail = fmtSeekRange(from, target, target < from - 0.01);
        seekNoticeTitleLabel_->setText(title);
        seekNoticeDetailLabel_->setText(detail);
        seekNoticeUntilMs_ = nowMs() + kSeekNoticeMs;
    }
    scrubPreviewSec_ = target;
    scrubHoldUntilMs_ = nowMs() + kSeekNoticeMs;
    brls::Logger::info("Player OSD seek direction=absolute from={:.1f} target={:.1f}",
                       from, target);
    touchOsd();
    updateOsd();
}

void PlayerActivity::handleSeekInput(double seconds) {
    // L/R are one-shot shoulders: exactly ±5 seconds per press, no repeat.
    seekRelativeWithOsd(seconds);
}

void PlayerActivity::beginDpadSeek(int direction) {
    if (direction == 0) return;
    const auto& buttons = brls::Application::getControllerState().buttons;
    const bool both = buttons[brls::BUTTON_NAV_LEFT] && buttons[brls::BUTTON_NAV_RIGHT];
    if (dpadSeekBlocked_) {
        if (!buttons[brls::BUTTON_NAV_LEFT] && !buttons[brls::BUTTON_NAV_RIGHT])
            dpadSeekBlocked_ = false;
        else
            return;
    }
    if (both) {
        finishDpadSeek(false);
        dpadSeekBlocked_ = true;
        return;
    }
    const double now = nowMs();
    if (dpadSeekDirection_ == 0) {
        if (scrubbing_) return;
        const auto st = MpvCore::instance().stats();
        dpadSeekDirection_ = direction;
        dpadSeekDragging_ = false;
        dpadSeekStartMs_ = now;
        dpadSeekLastTickMs_ = now;
        dpadSeekAnchorSec_ = st.timePos > 0.0 ? st.timePos : lastPositionSec_;
        scrubAnchorSec_ = dpadSeekAnchorSec_;
        scrubPreviewSec_ = dpadSeekAnchorSec_;
        scrubHoldUntilMs_ = 0.0;
        touchOsd();
        if (hintLabel_) hintLabel_->setText("←/→ 按住拖动进度 · 松开确认");
    }
    if (dpadSeekDirection_ == direction) dpadSeekLastInputMs_ = now;
    if (!seekDragTimer_.isRunning()) seekDragTimer_.start(16);
}

void PlayerActivity::tickDpadSeekDrag() {
    if (dpadSeekDirection_ == 0) {
        seekDragTimer_.stop();
        return;
    }
    const double now = nowMs();
    const auto& buttons = brls::Application::getControllerState().buttons;
    if (buttons[brls::BUTTON_NAV_LEFT] && buttons[brls::BUTTON_NAV_RIGHT]) {
        finishDpadSeek(false);
        dpadSeekBlocked_ = true;
        return;
    }
    // Read the live pad state rather than waiting for key-repeat silence:
    // a short tap must cancel before the 180ms drag threshold is reached.
    const bool directionHeld = dpadSeekDirection_ < 0
        ? buttons[brls::BUTTON_NAV_LEFT] : buttons[brls::BUTTON_NAV_RIGHT];
    if (!directionHeld) {
        finishDpadSeek(true);
        return;
    }
    if (!dpadSeekDragging_) {
        if (now - dpadSeekStartMs_ < 180.0) return;
        const auto st = MpvCore::instance().stats();
        const double duration = st.duration > 0.0 ? st.duration : lastDurationSec_;
        if (!(duration > 0.0)) return;
        dpadSeekDragging_ = true;
        dpadSeekLastTickMs_ = now;
        scrubbing_ = true;
        seekNoticeUntilMs_ = 0.0;
        brls::Logger::info("Player D-pad drag begin direction={} base={:.1f}",
                           dpadSeekDirection_, dpadSeekAnchorSec_);
        return;
    }
    const auto st = MpvCore::instance().stats();
    const double duration = st.duration > 0.0 ? st.duration : lastDurationSec_;
    if (!(duration > 0.0)) return;
    double dt = (now - dpadSeekLastTickMs_) / 1000.0;
    dpadSeekLastTickMs_ = now;
    if (dt < 0.0) dt = 0.0;
    scrubPreviewSec_ = advanceSeekDrag(scrubPreviewSec_, dpadSeekAnchorSec_,
                                       dpadSeekDirection_, dt, duration);
    scrubHoldUntilMs_ = 0.0;
    touchOsd();
    updateOsd();
}

void PlayerActivity::finishDpadSeek(bool commit) {
    seekDragTimer_.stop();
    const bool wasDragging = dpadSeekDragging_;
    dpadSeekDirection_ = 0;
    dpadSeekDragging_ = false;
    if (hintLabel_) hintLabel_->setText(kPlayerHint);
    if (!wasDragging) {
        if (commit) updateOsd();
        return;
    }
    const double target = scrubPreviewSec_;
    scrubbing_ = false;
    if (commit) {
        brls::Logger::info("Player D-pad drag release target={:.1f} mode=absolute", target);
        seekAbsoluteWithOsd(target);
    } else {
        scrubHoldUntilMs_ = 0.0;
        seekNoticeUntilMs_ = 0.0;
        touchOsd();
        updateOsd();
    }
}

void PlayerActivity::updateProgressVisual(double position, double duration) {
    if (!(duration > 0.0)) {
        if (progressHandle_) progressHandle_->setVisibility(brls::Visibility::GONE);
        return;
    }
    const double fraction = playbackFraction(position, duration);
    if (barFill_) barFill_->setWidthPercentage(static_cast<float>(fraction * 100.0));
    if (progressHandle_ && barHitBox_) {
        const float trackWidth = barHitBox_->getWidth();
        const float extent = scrubbing_ ? kProgressHandleActiveSize : kProgressHandleSize;
        progressHandle_->setWidth(extent);
        progressHandle_->setHeight(extent);
        progressHandle_->setPositionTop((kProgressHitHeight - extent) * 0.5f);
        progressHandle_->setPositionLeft(static_cast<float>(
            progressThumbLeft(position, duration, trackWidth, extent)));
        progressHandle_->setVisibility(trackWidth > 0.0f ? brls::Visibility::VISIBLE
                                                        : brls::Visibility::GONE);
    }
}

void PlayerActivity::savePlayerPreferences() {
    // Load existing preferences first so fields managed in settings (such as
    // danmakuSourceMode) are never wiped when adjusting volume/danmaku in-player.
    PlayerPreferences prefs = LocalStore::instance().playerPreferences();
    const auto st = MpvCore::instance().stats();
    prefs.volume = st.volume;
    prefs.muted = st.muted;
    if (videoView_) {
        const auto& dm = videoView_->danmaku();
        prefs.danmakuOpacity = dm.opacity();
        prefs.danmakuSpeed = dm.speedScale();
        prefs.danmakuFontScale = dm.fontScale();
        prefs.danmakuArea = dm.areaRatio();
        prefs.brightness = videoView_->brightness();
    }
    prefs.skipIntroSec = skipIntroSec_;
    prefs.skipOutroSec = skipOutroSec_;
    LocalStore::instance().savePlayerPreferences(prefs);
}

void PlayerActivity::saveProgress() {
    if (req_.bgmSubjectId <= 0 || req_.episode <= 0) return;
    const auto st = MpvCore::instance().stats();
    double pos = st.timePos > 0.0 ? st.timePos : lastPositionSec_;
    const double dur = st.duration > 0.0 ? st.duration : lastDurationSec_;
    if (dur <= 0.0 && pos <= 0.0) return;
    // Finished or nearly finished: next open starts from the beginning.
    if (dur > 0.0 && dur - pos < 5.0) pos = 0.0;
    if (pos < 1.0) pos = 0.0;
    LocalStore::instance().updateHistoryPosition(req_.bgmSubjectId, req_.episode, pos);
    brls::Logger::info("Player progress saved subject-{} ep={} pos={:.1f}",
                       req_.bgmSubjectId, req_.episode, pos);
}

void PlayerActivity::armOrConfirmBack() {
    const double now = nowMs();
    if (backConfirmArmed_ && now - lastBackMs_ <= 2500.0) {
        brls::Application::popActivity();
        return;
    }
    backConfirmArmed_ = true;
    lastBackMs_ = now;
    osdVisible_ = true;
    if (hintLabel_) hintLabel_->setText("再按一次 B 退出播放（进度会自动保存）");
    touchOsd();
    updateOsd();
}

void PlayerActivity::onContentAvailable() {
    auto* root = this->getContentView();
    // A playing video is an active media session: keep the console's screen
    // dimming/auto-sleep idle timer from darkening the video after a few minutes.
    setMediaPlaybackActive(true);
    lastActiveReportMs_ = nowMs();
    reportUserActiveForVideo();

    root->registerAction(uiText("暂停/继续"), brls::BUTTON_A, [this](brls::View*) {
        MpvCore::instance().togglePause();
        touchOsd();
        return true;
    });
    root->registerAction(uiText("返回"), brls::BUTTON_B, [this](brls::View*) {
        armOrConfirmBack();
        return true;
    });
    root->registerAction(uiText("弹幕开关"), brls::BUTTON_X, [this](brls::View*) {
        if (videoView_) {
            videoView_->danmaku().setEnabled(!videoView_->danmaku().enabled());
        }
        touchOsd();
        updateOsd();
        return true;
    });
    root->registerAction("OSD", brls::BUTTON_Y, [this](brls::View*) {
        osdVisible_ = !osdVisible_;
        if (osdVisible_) {
            touchOsd();
        } else {
            setOsdShown(false);
        }
        return true;
    });
    root->registerAction(uiText("静音"), brls::BUTTON_RSB, [this](brls::View*) {
        MpvCore::instance().toggleMute();
        const auto st = MpvCore::instance().stats();
        volumeNoticeUntilMs_ = nowMs() + 1500.0;
        showGestureNotice(st.muted ? "已静音" : "已取消静音",
                          uiFormat("音量 {0}%", {std::to_string(static_cast<int>(st.volume + 0.5))}));
        brls::Logger::info("Player mute {}", st.muted ? "on" : "off");
        savePlayerPreferences();
        touchOsd();
        updateOsd();
        return true;
    });
    root->registerAction(uiText("弹幕透明度"), brls::BUTTON_LSB, [this](brls::View*) {
        danmakuOpacityIndex_ = (danmakuOpacityIndex_ + 1) % 3;
        const double opacity = danmakuOpacityForIndex(danmakuOpacityIndex_);
        if (videoView_) videoView_->danmaku().setOpacity(static_cast<float>(opacity));
        danmakuNoticeUntilMs_ = nowMs() + 1500.0;
        brls::Logger::info("Danmaku opacity {:.0f}", opacity * 100.0);
        savePlayerPreferences();
        touchOsd();
        updateOsd();
        return true;
    });
    // L/R: fixed one-shot ±5 seconds (no long-press drag).
    root->registerAction(uiText("后退5秒 (L)"), brls::BUTTON_LB, [this](brls::View*) {
        handleSeekInput(-5.0);
        return true;
    });
    root->registerAction(uiText("前进5秒 (R)"), brls::BUTTON_RB, [this](brls::View*) {
        handleSeekInput(5.0);
        return true;
    });
    // ZL/ZR are deliberately consumed with no seeking action.
    root->registerAction(uiText("禁用 ZL"), brls::BUTTON_LT, [](brls::View*) { return true; });
    root->registerAction(uiText("禁用 ZR"), brls::BUTTON_RT, [](brls::View*) { return true; });
    // Left/right D-pad: press-and-hold drag; a short tap does not seek.
    root->registerAction(uiText("长按拖动快退"), brls::BUTTON_NAV_LEFT, [this](brls::View*) {
        beginDpadSeek(-1);
        return true;
    }, false, true);
    root->registerAction(uiText("长按拖动快进"), brls::BUTTON_NAV_RIGHT, [this](brls::View*) {
        beginDpadSeek(1);
        return true;
    }, false, true);
    root->registerAction(uiText("音量 +"), brls::BUTTON_NAV_UP, [this](brls::View*) {
        MpvCore::instance().adjustVolume(5.0);
        const auto st = MpvCore::instance().stats();
        volumeNoticeUntilMs_ = nowMs() + 1500.0;
        showGestureNotice(uiFormat("音量 {0}%", {std::to_string(static_cast<int>(st.volume + 0.5))}),
                          st.muted ? "已静音" : "右半屏上下滑动调节");
        brls::Logger::info("Player volume {:.0f}", st.volume);
        savePlayerPreferences();
        touchOsd();
        updateOsd();
        return true;
    }, false, true);
    root->registerAction(uiText("音量 -"), brls::BUTTON_NAV_DOWN, [this](brls::View*) {
        MpvCore::instance().adjustVolume(-5.0);
        const auto st = MpvCore::instance().stats();
        volumeNoticeUntilMs_ = nowMs() + 1500.0;
        showGestureNotice(uiFormat("音量 {0}%", {std::to_string(static_cast<int>(st.volume + 0.5))}),
                          st.muted ? "已静音" : "右半屏上下滑动调节");
        brls::Logger::info("Player volume {:.0f}", st.volume);
        savePlayerPreferences();
        touchOsd();
        updateOsd();
        return true;
    }, false, true);
    root->registerAction(uiText("弹幕速度"), brls::BUTTON_START, [this](brls::View*) {
        danmakuSpeedIndex_ = (danmakuSpeedIndex_ + 1) % 3;
        const double speed = danmakuSpeedForIndex(danmakuSpeedIndex_);
        if (videoView_) videoView_->danmaku().setSpeedScale(static_cast<float>(speed));
        danmakuSpeedNoticeUntilMs_ = nowMs() + 1500.0;
        brls::Logger::info("Danmaku speed {:.1f}", speed);
        savePlayerPreferences();
        touchOsd();
        updateOsd();
        return true;
    });
    root->registerAction(uiText("弹幕字号"), brls::BUTTON_BACK, [this](brls::View*) {
        danmakuFontIndex_ = (danmakuFontIndex_ + 1) % 3;
        const double scale = danmakuFontScaleForIndex(danmakuFontIndex_);
        if (videoView_) videoView_->danmaku().setFontScale(static_cast<float>(scale));
        danmakuFontNoticeUntilMs_ = nowMs() + 1500.0;
        brls::Logger::info("Danmaku font {:.2f}", scale);
        savePlayerPreferences();
        touchOsd();
        updateOsd();
        return true;
    });

    auto updateScrubFromX = [this](float x) {
        const auto st = MpvCore::instance().stats();
        const double duration = st.duration > 0.0 ? st.duration : lastDurationSec_;
        if (!barHitBox_ || !(duration > 0.0) || barHitBox_->getWidth() <= 0.0f) return;
        const brls::Rect frame = barHitBox_->getFrame();
        if (!(frame.size.width > 0.0f)) return;
        float pct = (x - frame.origin.x) / frame.size.width;
        if (pct < 0.0f) pct = 0.0f;
        if (pct > 1.0f) pct = 1.0f;
        if (!scrubbing_) {
            scrubAnchorSec_ = st.timePos > 0.0 ? st.timePos : lastPositionSec_;
            scrubbing_ = true;
            seekNoticeUntilMs_ = 0.0;
        }
        scrubPreviewSec_ = static_cast<double>(pct) * duration;
        scrubHoldUntilMs_ = 0.0;
        touchOsd();
        updateOsd();
    };

    // Touch: tap toggles the OSD; tap on the bar commits one absolute seek.
    // Dragging on the bar only previews, then commits once on release.
    root->addGestureRecognizer(new brls::TapGestureRecognizer(
        [this](brls::TapGestureStatus status, brls::Sound*) {
            if (status.state != brls::GestureState::END) return;
            brls::Box* hitTarget = barHitBox_ ? barHitBox_ : barBg_;
            if (osdShown_ && osdVisible_ && hitTarget && hitTarget->getWidth() > 0.0f) {
                brls::Rect frame = hitTarget->getFrame();
                if (frame.size.width > 0.0f && frame.pointInside(status.position)) {
                    const auto st = MpvCore::instance().stats();
                    if (st.duration > 0.0) {
                        float pct = (status.position.x - frame.origin.x) / frame.size.width;
                        if (pct < 0.0f) pct = 0.0f;
                        if (pct > 1.0f) pct = 1.0f;
                        seekAbsoluteWithOsd(static_cast<double>(pct) * st.duration);
                    }
                    return;
                }
            }
            if (!osdVisible_) {
                osdVisible_ = true;
                touchOsd();
                updateOsd();
            } else if (osdShown_) {
                setOsdShown(false);
            } else {
                touchOsd();
                updateOsd();
            }
        }));
    root->addGestureRecognizer(new brls::PanGestureRecognizer(
        [this, updateScrubFromX](brls::PanGestureStatus state, brls::Sound*) {
            // Dragging on the progress bar previews with 小N's head and only
            // sends one absolute seek when the finger lifts.
            brls::Box* hitTarget = barHitBox_ ? barHitBox_ : barBg_;
            if (state.state == brls::GestureState::UNSURE) {
                if (dpadSeekDirection_ != 0) finishDpadSeek(false);
                // PanGestureRecognizer rewrites startPosition once movement
                // crosses its threshold. Remember the original finger-down
                // location instead, or a quick long drag leaves the bar and
                // degenerates into the relative-swipe shortcut.
                scrubStartInBar_ = false;
                if (osdShown_ && osdVisible_ && hitTarget && hitTarget->getWidth() > 0.0f) {
                    brls::Rect downFrame = hitTarget->getFrame();
                    scrubStartInBar_ = downFrame.size.width > 0.0f &&
                                       downFrame.pointInside(state.position);
                    brls::Logger::info(
                        "Player scrub down=({:.1f},{:.1f}) frame=({:.1f},{:.1f},{:.1f},{:.1f}) inside={}",
                        state.position.x, state.position.y, downFrame.origin.x, downFrame.origin.y,
                        downFrame.size.width, downFrame.size.height, scrubStartInBar_);
                }
                return;
            }
            const bool gestureActive = state.state == brls::GestureState::START ||
                                       state.state == brls::GestureState::STAY ||
                                       state.state == brls::GestureState::END;
            if (gestureActive) {
                if (scrubStartInBar_ && osdShown_ && osdVisible_) {
                    updateScrubFromX(state.position.x);
                } else if (!scrubbing_ && !touchLongPressActive_) {
                    // Horizontal swipe anywhere on the video pulls the
                    // progress preview. START is the first moved frame.
                    const auto st = MpvCore::instance().stats();
                    touchSeekBaseSec_ =
                        st.timePos > 0.0 ? st.timePos : lastPositionSec_;
                    scrubAnchorSec_ = touchSeekBaseSec_;
                    scrubbing_ = true;
                    scrubPreviewSec_ = touchSeekBaseSec_;
                    scrubHoldUntilMs_ = 0.0;
                }
                if (scrubbing_ && !scrubStartInBar_ && !touchLongPressActive_) {
                    const double duration = MpvCore::instance().stats().duration > 0.0
                                                ? MpvCore::instance().stats().duration
                                                : lastDurationSec_;
                    double target = touchSeekBaseSec_ +
                        (state.position.x - state.startPosition.x) / 1280.0 * 120.0;
                    if (target < 0.0) target = 0.0;
                    if (duration > 0.0 && target > duration) target = duration;
                    scrubPreviewSec_ = target;
                    touchOsd();
                    updateOsd();
                }
                if (state.state == brls::GestureState::END && scrubbing_) {
                    const double target = scrubPreviewSec_;
                    scrubbing_ = false;
                    scrubStartInBar_ = false;
                    seekAbsoluteWithOsd(target);
                }
                return;
            }
            if (state.state == brls::GestureState::INTERRUPTED && scrubbing_) {
                scrubbing_ = false;
                scrubStartInBar_ = false;
                scrubHoldUntilMs_ = 0.0;
                updateOsd();
                return;
            }
            scrubStartInBar_ = false;
        },
        brls::PanAxis::HORIZONTAL));

    // Touch brightness (left half) / volume (right half): vertical drag.
    root->addGestureRecognizer(new brls::PanGestureRecognizer(
        [this](brls::PanGestureStatus state, brls::Sound*) {
            if (state.state == brls::GestureState::UNSURE) return;
            if (state.state == brls::GestureState::FAILED ||
                state.state == brls::GestureState::INTERRUPTED) {
                touchVerticalActive_ = false;
                return;
            }
            const float windowW = static_cast<float>(brls::Application::windowWidth > 0
                                                          ? brls::Application::windowWidth
                                                          : 1280);
            const float windowH = static_cast<float>(brls::Application::windowHeight > 0
                                                          ? brls::Application::windowHeight
                                                          : 720);
            if (state.state == brls::GestureState::START) {
                touchVerticalActive_ = true;
                touchVerticalBrightness_ = state.startPosition.x < windowW * 0.5f;
                if (touchVerticalBrightness_) {
                    touchVerticalStartBrightness_ = videoView_ ? videoView_->brightness() : 1.0;
                } else {
                    touchVerticalStartVolume_ = MpvCore::instance().stats().volume;
                }
            }
            if (!touchVerticalActive_) return;
            const double upward = (state.startPosition.y - state.position.y) / (windowH * 0.85);
            if (touchVerticalBrightness_) {
                if (!videoView_) return;
                const double value = std::clamp(touchVerticalStartBrightness_ + upward, 0.2, 1.0);
                videoView_->setBrightness(static_cast<float>(value));
                brightnessNoticeUntilMs_ = nowMs() + 1500.0;
                showGestureNotice(uiFormat("屏幕亮度 {0}%",
                                           {std::to_string(static_cast<int>(value * 100.0 + 0.5))}),
                                  "左半屏上下滑动调节亮度");
            } else {
                const double value = std::clamp(touchVerticalStartVolume_ + upward * 100.0, 0.0, 100.0);
                MpvCore::instance().setVolume(value);
                volumeNoticeUntilMs_ = nowMs() + 1500.0;
                showGestureNotice(uiFormat("音量 {0}%",
                                           {std::to_string(static_cast<int>(value + 0.5))}),
                                  "右半屏上下滑动调节音量");
            }
            if (state.state == brls::GestureState::END) {
                touchVerticalActive_ = false;
                savePlayerPreferences();
            }
        },
        brls::PanAxis::VERTICAL));

    // Touch long-press: temporary 2x, restore previous speed on release.
    root->addGestureRecognizer(new TouchLongPressGesture(
        [this]() {
            auto st = MpvCore::instance().stats();
            touchLongPressRestoreSpeed_ = st.speed > 0.0 ? st.speed : 1.0;
            touchLongPressActive_ = true;
            MpvCore::instance().setSpeed(2.0);
            showGestureNotice("2× 快进", "按住屏幕临时2倍速 · 松开恢复",
                              600000.0);
            brls::Logger::info("Touch long-press fast forward 2x");
        },
        [this]() {
            if (!touchLongPressActive_) return;
            touchLongPressActive_ = false;
            MpvCore::instance().setSpeed(touchLongPressRestoreSpeed_);
            showGestureNotice("已恢复原速", "松开屏幕结束快进", 900.0);
            brls::Logger::info("Touch long-press released speed={:.2f}",
                               touchLongPressRestoreSpeed_);
        }));

    std::string err;
    if (!MpvCore::instance().init(&err)) {
        if (statsLabel_) statsLabel_->setText(uiFormat("mpv 初始化失败: {0}", {err}));
        return;
    }
    const PlayerPreferences prefs = LocalStore::instance().playerPreferences();
    MpvCore::instance().setVolume(prefs.volume);
    MpvCore::instance().setMuted(prefs.muted);
    if (videoView_) {
        auto& dm = videoView_->danmaku();
        dm.setOpacity(static_cast<float>(prefs.danmakuOpacity));
        dm.setSpeedScale(static_cast<float>(prefs.danmakuSpeed));
        dm.setFontScale(static_cast<float>(prefs.danmakuFontScale));
        dm.setAreaRatio(static_cast<float>(prefs.danmakuArea));
        videoView_->setBrightness(static_cast<float>(prefs.brightness));
    }
    danmakuOpacityIndex_ = danmakuOpacityIndexFromValue(prefs.danmakuOpacity);
    danmakuSpeedIndex_ = danmakuSpeedIndexFromValue(prefs.danmakuSpeed);
    danmakuFontIndex_ = danmakuFontIndexFromValue(prefs.danmakuFontScale);
    skipIntroSec_ = prefs.skipIntroSec;
    skipOutroSec_ = prefs.skipOutroSec;
    skipIntroApplied_ = false;
    skipOutroApplied_ = false;
    brls::Logger::info(
        "Player prefs volume={:.0f} muted={} opacity={:.0f} speed={:.1f} font={:.0f} area={:.0f} brightness={:.0f}",
        prefs.volume, prefs.muted ? "on" : "off", prefs.danmakuOpacity * 100.0,
        prefs.danmakuSpeed, prefs.danmakuFontScale * 100.0, prefs.danmakuArea * 100.0,
        prefs.brightness * 100.0);

    MpvCore::instance().setFrameCallback([this]() {
        if (videoView_) videoView_->invalidate();
    });

    MpvCore::instance().play(req_.url, req_.headers, req_.startPositionSec);
    if (!req_.subtitlePath.empty() && prefs.englishSubtitles) {
        MpvCore::instance().addSubtitle(req_.subtitlePath, req_.subtitleLabel,
                                        req_.subtitleLanguage);
        brls::Logger::info("Player English subtitle attached lang={} label={} source={}",
                           req_.subtitleLanguage, req_.subtitleLabel,
                           req_.subtitlePath.substr(req_.subtitlePath.rfind('/') + 1));
    } else if (!req_.subtitlePath.empty()) {
        brls::Logger::info("Player English subtitle attached=no preference=off");
    }
    brls::Logger::info("Player opened subject={} ep={}", req_.bgmSubjectId, req_.episode);
    if (req_.startPositionSec > 0.0) {
        brls::Logger::info("Player resume subject-{} ep={} from {:.1f}s",
                           req_.bgmSubjectId, req_.episode, req_.startPositionSec);
    }
    loadDanmakuAsync();

    seekDragTimer_.setCallback([this]() { tickDpadSeekDrag(); });
    touchOsd();  // 播放开始时先显示 OSD 5 秒，再进入自动隐藏
    osdTimer_.setCallback([this]() {
        if (backConfirmArmed_ && nowMs() - lastBackMs_ > 2500.0) {
            backConfirmArmed_ = false;
            if (hintLabel_) hintLabel_->setText(kPlayerHint);
        }
        // 无输入 5 秒且播放中则自动隐藏 OSD；暂停或正在加载/缓冲时保持可见，
        // 让实时加载速率持续可读。
        if (osdShown_ && osdVisible_ && nowMs() - lastInputMs_ > 5000.0) {
            const auto st = MpvCore::instance().stats();
            if (!touchLongPressActive_ && !st.paused && !needsLoadingOsd(st, playbackStarted_) &&
                MpvCore::instance().lastError() == 0)
                setOsdShown(false);
        }
        updateOsd();
    });
    osdTimer_.start(250);
}

void PlayerActivity::updateOsd() {
    const auto st = MpvCore::instance().stats();
    if (st.timePos > 0.0) lastPositionSec_ = st.timePos;
    if (st.timePos > 0.01) playbackStarted_ = true;
    if (st.duration > 0.0) lastDurationSec_ = st.duration;
    if (st.timePos > 0.5) hadPlaybackProgress_ = true;
    const int playbackError = MpvCore::instance().lastError();
    const bool playbackFinished = playbackError == 0 && st.eof;
    const double now = nowMs();
    const bool loadingNow = playbackError == 0 && !playbackFinished &&
                            needsLoadingOsd(st, playbackStarted_);
    if (loadingNow && osdVisible_ && !osdShown_) setOsdShown(true);
    if (loadingNow != bufferingOsdActive_) {
        brls::Logger::info(
            "Player OSD load {} started={} pausedForCache={} cache={:.1f}s state={} speed={:.0f}B/s",
            loadingNow ? "begin" : "end", playbackStarted_, st.pausedForCache, st.cacheTime,
            st.cacheBufferingState, st.cacheSpeed);
        bufferingOsdActive_ = loadingNow;
        lastBufferingLogMs_ = loadingNow ? now : 0.0;
    }
    if (loadingNow && now - lastBufferingLogMs_ >= 1000.0) {
        brls::Logger::info(
            "Player OSD loading speed={:.0f}B/s cache={:.1f}s state={} pausedForCache={}",
            st.cacheSpeed, st.cacheTime, st.cacheBufferingState, st.pausedForCache);
        lastBufferingLogMs_ = now;
    }
    if (bufferingPopup_ && bufferingFill_ && bufferingTitleLabel_ && bufferingDetailLabel_) {
        const bool showBuffering = loadingNow && osdVisible_ && osdShown_;
        bufferingPopup_->setVisibility(showBuffering ? brls::Visibility::VISIBLE
                                                     : brls::Visibility::GONE);
        if (showBuffering) {
            const int percent = std::max(0, std::min(100, st.cacheBufferingState));
            // No labels: the square itself is the bar, so only the two values
            // remain inside it (percentage above, live transfer rate below).
            bufferingTitleLabel_->setText(std::to_string(percent) + "%");
            bufferingDetailLabel_->setText(fmtTransferRate(st.cacheSpeed));
            bufferingFill_->setHeightPercentage(static_cast<float>(percent));
        }
    }
    if (playbackError != 0 || playbackFinished) {
        // Do not leave a failed source as a silent frozen picture: keep the
        // OSD up so the user can see why playback stopped (or that it ended)
        // and go back to pick another road/source. keep-open=yes keeps the last
        // frame stable at EOF instead of tearing down the video chain.
        osdVisible_ = true;
        if (!osdShown_) setOsdShown(true);
    }
    if (playbackError != 0 && !playbackFailureHandled_) {
        playbackFailureHandled_ = true;
        if (!hadPlaybackProgress_ && req_.onPlaybackFailed) {
            // A source can resolve to an m3u8/mp4 URL that curl accepts but
            // mpv/FFmpeg cannot open (the observed Fantuan/blbl TLS failure).
            // Do not strand the user on the error screen: pop this player and
            // let DetailActivity resolve the next candidate at the same episode.
            auto fallback = std::move(req_.onPlaybackFailed);
            req_.onPlaybackFailed = nullptr;
            autoFallbackPending_ = true;
            osdVisible_ = true;
            if (!osdShown_) setOsdShown(true);
            brls::Logger::warning("Player auto fallback subject={} ep={} error={}",
                                  req_.bgmSubjectId, req_.episode, playbackError);
            brls::sync([fallback = std::move(fallback)]() mutable {
                brls::Application::popActivity();
                if (fallback) fallback();
            });
        } else {
            brls::Logger::warning("Player playback failed without fallback subject={} ep={} error={}",
                                  req_.bgmSubjectId, req_.episode, playbackError);
        }
    }
    if (!st.paused && now - lastActiveReportMs_ > 10000.0) {
        lastActiveReportMs_ = now;
        reportUserActiveForVideo();
    }
    if (shouldSkipIntro(st.timePos, st.duration, skipIntroSec_, skipIntroApplied_)) {
        skipIntroApplied_ = true;
        MpvCore::instance().seekAbsolute(skipIntroSec_);
        skipNoticeUntilMs_ = nowMs() + 2500.0;
        skipNoticeOutro_ = false;
        brls::Logger::info("Player skip intro to {:.0f}", skipIntroSec_);
        touchOsd();
    } else if (shouldSkipOutro(st.timePos, st.duration, skipOutroSec_, skipOutroApplied_)) {
        skipOutroApplied_ = true;
        MpvCore::instance().seekAbsolute(st.duration);
        skipNoticeUntilMs_ = nowMs() + 2500.0;
        skipNoticeOutro_ = true;
        brls::Logger::info("Player skip outro {:.0f}s before end", skipOutroSec_);
        touchOsd();
    }
    if (!osdShown_ || !osdVisible_) return;
    if (seekNoticeBox_) {
        if (scrubbing_) {
            const double duration = st.duration > 0.0 ? st.duration : lastDurationSec_;
            seekNoticeTitleLabel_->setText(
                uiFormat("拖动到 {0}", {fmtTime(scrubPreviewSec_)}));
            seekNoticeDetailLabel_->setText(
                duration > 0.0
                    ? uiFormat("总时长 {0} · 松开确认", {fmtTime(duration)})
                    : uiText("松开确认定位"));
            seekNoticeUntilMs_ = now + 1000.0;
        }
        seekNoticeBox_->setVisibility(!loadingNow && now < seekNoticeUntilMs_ ? brls::Visibility::VISIBLE
                                                               : brls::Visibility::GONE);
    }
    if (titleLabel_) {
        std::string title = req_.title.empty() ? "KazumiNX Player" : req_.title;
        if (std::fabs(st.speed - 1.0) > 0.01) {
            char speedBuf[24];
            std::snprintf(speedBuf, sizeof(speedBuf), " · %g×", st.speed);
            title += speedBuf;
        }
        titleLabel_->setText(title);
    }
    const bool dmOn = videoView_ && videoView_->danmaku().enabled();
    const size_t dmCount = videoView_ ? videoView_->danmaku().totalCount() : 0;

    auto numberText = [](double value, const char* format) {
        char number[32];
        std::snprintf(number, sizeof(number), format, value);
        return std::string(number);
    };
    std::string statusText;
    if (playbackError != 0) {
        if (autoFallbackPending_) {
            statusText = uiText("当前线路无法播放，正在自动尝试其它来源...");
        } else {
            statusText = uiText("播放失败：当前线路无法加载视频，请按 B 返回并更换线路或播放源");
        }
    } else if (playbackFinished) {
        statusText = uiText("播放完毕 · 按 B 返回选集");
    } else if (nowMs() < skipNoticeUntilMs_) {
        if (skipNoticeOutro_) {
            statusText =
                uiFormat("已跳过片尾 {0} 秒", {numberText(skipOutroSec_, "%.0f")});
        } else {
            statusText =
                uiFormat("已跳过片头 {0} 秒", {numberText(skipIntroSec_, "%.0f")});
        }
    } else if (nowMs() < danmakuFontNoticeUntilMs_) {
        statusText = uiFormat(
            "弹幕字号：{0}%",
            {numberText(danmakuFontScaleForIndex(danmakuFontIndex_) * 100.0, "%.0f")});
    } else if (nowMs() < danmakuSpeedNoticeUntilMs_) {
        statusText =
            uiFormat("弹幕速度：{0}x", {numberText(danmakuSpeedForIndex(danmakuSpeedIndex_), "%.1f")});
    } else if (nowMs() < danmakuNoticeUntilMs_) {
        statusText = uiFormat(
            "弹幕透明度：{0}%",
            {numberText(danmakuOpacityForIndex(danmakuOpacityIndex_) * 100.0, "%.0f")});
    } else if (nowMs() < volumeNoticeUntilMs_) {
        statusText = uiFormat(st.muted ? "已静音 · 音量：{0}%" : "音量：{0}%",
                              {numberText(st.volume, "%.0f")});
    } else if (nowMs() < brightnessNoticeUntilMs_ && videoView_) {
        statusText = uiFormat("屏幕亮度：{0}%",
                              {numberText(videoView_->brightness() * 100.0f, "%.0f")});
    } else if (loadingNow) {
        static const char spinner[] = {'|', '/', '-', '\\'};
        const char frame = spinner[static_cast<size_t>(now / 180.0) % 4];
        std::string loading = uiText(playbackStarted_ ? "正在缓冲 " : "正在加载 ");
        loading += frame;
        loading += "  ";
        loading += " · " + uiText(fmtTransferRate(st.cacheSpeed));
        if (st.pausedForCache && st.cacheBufferingState > 0) {
            loading +=
                uiFormat(" · 缓存 {0}%", {std::to_string(st.cacheBufferingState)});
        }
        if (st.cacheTime > st.timePos + 0.5) {
            loading += uiText(" · 已缓冲至 ") + fmtTime(st.cacheTime);
        }
        statusText = loading;
    } else if (debugStats_) {
        // R3 debug layer only; the default top OSD stays title + danmaku source.
        statusText = uiFormat(
            "{0} / {1} | hwdec={2} | codec={3} | drop={4} | 弹幕:{5}({6})",
            {fmtTime(st.timePos), fmtTime(st.duration), st.hwdec.empty() ? "-" : st.hwdec,
             st.videoCodec.empty() ? "-" : st.videoCodec,
             std::to_string(st.droppedFrames + st.voDroppedFrames),
             dmOn ? uiText(danmakuSource_) : uiText("关"), std::to_string(dmCount)});
    } else {
        if (!dmOn || danmakuSource_ != "加载中...") {
            statusText = uiFormat("弹幕：{0}({1})",
                                  {dmOn ? uiText(danmakuSource_) : uiText("关"),
                                   std::to_string(dmCount)});
        } else {
            statusText = uiText("弹幕：加载中...");
        }
    }
    statsLabel_->setText(statusText);

    // 底部进度条与时间行
    if (bottomBox_) {
        if (!scrubbing_ && scrubHoldUntilMs_ > 0.0 && now >= scrubHoldUntilMs_ && !st.seeking) {
            scrubHoldUntilMs_ = 0.0;
        }
        const bool previewActive = scrubbing_ || scrubHoldUntilMs_ > 0.0;
        const double shownPosition = previewActive ? scrubPreviewSec_ : st.timePos;
        if (timeLabel_) {
            if (previewActive) {
                timeLabel_->setText(fmtTime(shownPosition) + " / " + fmtTime(st.duration) +
                                    (scrubbing_ ? uiText(" · 松开定位")
                                                : uiText(" · 正在定位…")));
                // Scrubbing uses the same neutral color as normal OSD time;
                // seek/rewind feedback deliberately has no accent color.
                timeLabel_->setTextColor(nvgRGB(220, 230, 245));
            } else {
                std::string remain;
                if (st.duration > shownPosition && st.duration > 0.0) {
                    remain = uiText(" · 剩余 ") + fmtTime(st.duration - shownPosition);
                }
                std::string cacheInfo;
                if (st.cacheTime > st.timePos + 1.0 && st.duration > 0.0) {
                    cacheInfo = uiText(" · 缓冲至 ") + fmtTime(st.cacheTime);
                }
                if (st.cacheSpeed > 0.0) {
                    cacheInfo += " · " + fmtTransferRate(st.cacheSpeed);
                }
                timeLabel_->setText(fmtTime(shownPosition) + " / " + fmtTime(st.duration) +
                                    remain + cacheInfo);
                timeLabel_->setTextColor(nvgRGB(220, 230, 245));
            }
        }
        if (pauseBadge_) {
            if (playbackFinished) {
                pauseBadge_->setText("■ 播放完毕");
                pauseBadge_->setVisibility(brls::Visibility::VISIBLE);
            } else if (scrubbing_) {
                if (scrubPreviewSec_ + 0.25 < scrubAnchorSec_) {
                    pauseBadge_->setText(uiText("← 拖动定位"));
                } else if (scrubPreviewSec_ > scrubAnchorSec_ + 0.25) {
                    pauseBadge_->setText(uiText("→ 拖动定位"));
                } else {
                    pauseBadge_->setText(uiText("↔ 拖动定位"));
                }
                pauseBadge_->setVisibility(brls::Visibility::VISIBLE);
            } else {
                pauseBadge_->setText("▶‖ 已暂停");
                pauseBadge_->setVisibility(st.paused ? brls::Visibility::VISIBLE
                                                     : brls::Visibility::GONE);
            }
        }
        updateProgressVisual(shownPosition, st.duration);
        if (st.duration > 0.0) {
            if (barCache_) {
                barCache_->setWidthPercentage(
                    static_cast<float>(playbackFraction(st.cacheTime, st.duration) * 100.0));
                barCache_->setVisibility(st.cacheTime > 0.0 ? brls::Visibility::VISIBLE
                                                            : brls::Visibility::GONE);
            }
        }
    }
}

void PlayerActivity::loadDanmakuAsync() {
    danmakuRequested_ = true;
    if (req_.bgmSubjectId <= 0) {
        // 无 Bangumi ID 的测试流：使用演示弹幕（仅测试构建内容，不影响发版路径）
        if (videoView_) videoView_->danmaku().setEntries(makeDemoDanmaku());
        danmakuSource_ = "演示";
        updateOsd();
        return;
    }

    const int bgmId = req_.bgmSubjectId;
    const int ep = req_.episode;
    const std::string subjectName = req_.subjectName;
    auto alive = alive_;
    const int sourceMode = LocalStore::instance().playerPreferences().danmakuSourceMode;
    brls::Logger::info("Danmaku request start subject={} ep={} mode={} at={:.1f}s",
                       bgmId, ep, sourceMode, lastPositionSec_);

    TaskWorker::instance().post([this, bgmId, ep, subjectName, alive, sourceMode]() {
        // Stabilization window: an unplayable candidate is popped by mpv
        // failure in ~1.3-1.7s. Waiting 2s before any network lets that player
        // die first, so abandoned candidates never waste multi-source loads.
        // A healthy candidate starts fetching before its first decoded frame
        // (which can take ~8s on the real CDN used in the audit).
        for (int tick = 0; tick < 20; ++tick) {
            if (!*alive || TaskWorker::instance().isStopping()) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (!*alive || TaskWorker::instance().isStopping()) return;
        brls::Logger::info("Danmaku fetch begin subject={} ep={} mode={}", bgmId, ep, sourceMode);
        auto res = DanmakuSourceRegistry::instance().load(bgmId, ep, subjectName, sourceMode);

        brls::sync([this, alive, sourceMode, res]() mutable {
            if (!*alive || !videoView_) return;
            if (res.ok()) {
                danmakuSource_ = res.sourceName;
                videoView_->danmaku().setEntries(std::move(res.result.entries));
                brls::Logger::info("Danmaku loaded source={} entries={} mode={}",
                                   danmakuSource_, videoView_->danmaku().totalCount(),
                                   sourceMode);
            } else {
                danmakuSource_ = "无匹配";
                brls::Logger::warning("danmaku load failed: {}", res.sourceError);
            }
            updateOsd();
        });
    });
}

}  // namespace kazumi
