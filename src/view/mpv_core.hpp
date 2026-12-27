#pragma once

#include <mpv/client.h>
#if defined(__SWITCH__)
#include <mpv/render_dk3d.h>
#endif

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace kazumi {

struct PlayerStats {
    std::string hwdec;
    std::string videoCodec;
    int64_t droppedFrames = 0;
    int64_t voDroppedFrames = 0;
    double containerFps = 0.0;
    double timePos = 0.0;
    double duration = 0.0;
    double cacheTime = 0.0;  // demuxer-cache-time, 0 = 不可用
    double cacheSpeed = 0.0; // cache-speed: current I/O bytes per second, 0 = 尚未测得
    int cacheBufferingState = 0; // 0–100% cache fill needed before playback resumes
    bool pausedForCache = false;
    bool seeking = false;
    bool paused = false;
    bool eof = false;
    double speed = 1.0;
    double volume = 100.0;
    bool muted = false;
};

class MpvCore {
public:
    static MpvCore& instance();

    bool init(std::string* error = nullptr);
    void shutdown();
    [[nodiscard]] bool ready() const { return handle_ != nullptr; }

    void play(const std::string& url,
              const std::vector<std::pair<std::string, std::string>>& httpHeaders = {},
              double startSec = 0.0);
    // Select an external subtitle file immediately (mpv sub-add). Used for a
    // validated English VTT cached by the English source resolver.
    void addSubtitle(const std::string& path, const std::string& label = "English",
                     const std::string& language = "en");
    void stop();
    void togglePause();
    void seekBy(double seconds);
    void seekAbsolute(double seconds);
    void setSpeed(double speed);
    void adjustVolume(double delta);
    void toggleMute();
    void setVolume(double volume);
    void setMuted(bool muted);
    // Share the configured cache tier with mpv's forward/back demux buffers.
    void setCacheBudgetMb(int megabytes);

    [[nodiscard]] PlayerStats stats() const;
    // Last mpv END_FILE error code (0 while loading or playing normally).
    [[nodiscard]] int lastError() const { return lastError_.load(); }
    void renderFrame();
    void setFrameCallback(std::function<void()> cb);
    void wakeup();

private:
    MpvCore() = default;
    ~MpvCore();
    MpvCore(const MpvCore&) = delete;
    MpvCore& operator=(const MpvCore&) = delete;

    void eventLoop();

    mpv_handle* handle_ = nullptr;
    mpv_render_context* render_ = nullptr;
    std::thread eventThread_;
    std::atomic<bool> running_{false};
    std::atomic<int> lastError_{0};
    int cacheBudgetMb_ = 50;
    mutable std::mutex callbackMu_;
    std::function<void()> frameCallback_;

#if defined(__SWITCH__)
    DkFence readyFence_{};
    DkFence doneFence_{};
    mpv_deko3d_fbo fbo_{nullptr, &readyFence_, &doneFence_, 1280, 720, DkImageFormat_RGBA8_Unorm};
    mpv_render_param renderParams_[3] = {
        {MPV_RENDER_PARAM_DEKO3D_FBO, &fbo_},
        {MPV_RENDER_PARAM_INVALID, nullptr},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
#else
    mpv_render_param renderParams_[1] = {{MPV_RENDER_PARAM_INVALID, nullptr}};
#endif
};

}  // namespace kazumi
