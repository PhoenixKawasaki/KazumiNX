#pragma once

#include <borealis.hpp>

#include <atomic>
#include <functional>
#include <memory>
#include <string>

#include "core/http.hpp"

namespace kazumi {

class VideoView;

struct PlayRequest {
    std::string title;
    std::string subjectName;  // 番剧名（弹幕源关键词搜索兜底用）
    std::string url;
    HeaderList headers;
    // Pre-validated English VTT cached on SD. Empty for ordinary sources.
    std::string subtitlePath;
    std::string subtitleLabel;
    std::string subtitleLanguage;
    int bgmSubjectId = 0;
    int episode = 1;
    double startPositionSec = 0.0;
    // Set by DetailActivity when more resolved-source candidates remain. Called
    // once if mpv cannot start this URL, so the detail page can auto-fallback.
    std::function<void()> onPlaybackFailed;
};

class PlayerActivity : public brls::Activity {
public:
    explicit PlayerActivity(PlayRequest req);
    ~PlayerActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;
    bool isTranslucent() override { return false; }

private:
    void updateOsd();
    void loadDanmakuAsync();
    void buildBottomOsd(brls::Box* root);
    void touchOsd();          // 任意按键后显示 OSD 并重置自动隐藏
    void setOsdShown(bool shown);
    void saveProgress();
    void savePlayerPreferences();
    void armOrConfirmBack();
    void seekRelativeWithOsd(double seconds);
    void seekAbsoluteWithOsd(double targetSec);
    void showGestureNotice(const std::string& title, const std::string& detail, double ms = 1500.0);
    void handleSeekInput(double seconds);
    void beginDpadSeek(int direction);
    void tickDpadSeekDrag();
    void finishDpadSeek(bool commit);
    void updateProgressVisual(double position, double duration);
    static double nowMs();

    PlayRequest req_;
    VideoView* videoView_ = nullptr;
    brls::Box* osdBox_ = nullptr;
    brls::Label* titleLabel_ = nullptr;
    brls::Label* statsLabel_ = nullptr;
    brls::Label* hintLabel_ = nullptr;
    bool osdVisible_ = true;   // Y 键总开关
    bool osdShown_ = true;     // 自动隐藏的当前状态
    bool debugStats_ = true;   // 始终显示hwdec/codec/drop等调试信息
    bool backConfirmArmed_ = false;
    double lastBackMs_ = 0.0;
    double lastPositionSec_ = 0.0;
    double lastDurationSec_ = 0.0;
    double volumeNoticeUntilMs_ = 0.0;
    double danmakuNoticeUntilMs_ = 0.0;
    double danmakuSpeedNoticeUntilMs_ = 0.0;
    double danmakuFontNoticeUntilMs_ = 0.0;
    int danmakuOpacityIndex_ = 0;
    int danmakuSpeedIndex_ = 0;
    int danmakuFontIndex_ = 0;
    double skipIntroSec_ = 0.0;
    double skipOutroSec_ = 0.0;
    bool skipIntroApplied_ = false;
    bool skipOutroApplied_ = false;
    double skipNoticeUntilMs_ = 0.0;
    bool skipNoticeOutro_ = false;
    double lastActiveReportMs_ = 0.0;
    double lastInputMs_ = 0.0;
    bool hadPlaybackProgress_ = false;
    bool playbackFailureHandled_ = false;
    bool autoFallbackPending_ = false;
    bool danmakuRequested_ = false;
    std::string danmakuSource_ = "加载中...";  // 当前弹幕源名（OSD 展示用）
    brls::Box* bottomBox_ = nullptr;
    brls::Label* timeLabel_ = nullptr;
    brls::Label* pauseBadge_ = nullptr;
    brls::Box* barHitBox_ = nullptr;
    brls::Box* barTrack_ = nullptr;
    brls::Box* barBg_ = nullptr;
    brls::Box* barCache_ = nullptr;
    brls::Box* barFill_ = nullptr;
    brls::Image* progressHandle_ = nullptr;
    brls::Box* seekNoticeBox_ = nullptr;
    brls::Label* seekNoticeTitleLabel_ = nullptr;
    brls::Label* seekNoticeDetailLabel_ = nullptr;
    brls::Box* bufferingPopup_ = nullptr;
    brls::Box* bufferingFill_ = nullptr;
    brls::Label* bufferingTitleLabel_ = nullptr;
    brls::Label* bufferingDetailLabel_ = nullptr;
    double seekNoticeUntilMs_ = 0.0;
    bool scrubbing_ = false;
    double scrubPreviewSec_ = 0.0;
    double scrubAnchorSec_ = 0.0;
    double scrubHoldUntilMs_ = 0.0;
    bool scrubStartInBar_ = false;
    double touchSeekBaseSec_ = 0.0;
    bool touchVerticalActive_ = false;
    bool touchVerticalBrightness_ = false;
    double touchVerticalStartBrightness_ = 1.0;
    double touchVerticalStartVolume_ = 100.0;
    bool touchLongPressActive_ = false;
    double touchLongPressRestoreSpeed_ = 1.0;
    double brightnessNoticeUntilMs_ = 0.0;
    int dpadSeekDirection_ = 0;
    bool dpadSeekDragging_ = false;
    bool dpadSeekBlocked_ = false;
    double dpadSeekStartMs_ = 0.0;
    double dpadSeekLastInputMs_ = 0.0;
    double dpadSeekLastTickMs_ = 0.0;
    double dpadSeekAnchorSec_ = 0.0;
    brls::RepeatingTimer seekDragTimer_;
    bool bufferingOsdActive_ = false;
    bool playbackStarted_ = false;
    double lastBufferingLogMs_ = 0.0;
    brls::RepeatingTimer osdTimer_;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

}  // namespace kazumi
