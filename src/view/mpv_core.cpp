#include "view/mpv_core.hpp"
#include "core/player_math.hpp"

#include <borealis.hpp>
#if defined(__SWITCH__)
#include <borealis/platforms/switch/switch_video.hpp>
#endif

#include <cctype>
#include <clocale>
#include <cstdio>

namespace kazumi {
namespace {

std::string mpvErr(int rc) {
    const char* s = mpv_error_string(rc);
    return s ? std::string(s) : "unknown mpv error";
}

void setOpt(mpv_handle* h, const char* k, const char* v) {
    const int rc = mpv_set_option_string(h, k, v);
    if (rc < 0) brls::Logger::warning("mpv option {}={} failed: {}", k, v, mpvErr(rc));
}

int64_t getInt(mpv_handle* h, const char* k) {
    int64_t v = 0;
    return mpv_get_property(h, k, MPV_FORMAT_INT64, &v) < 0 ? 0 : v;
}

double getDouble(mpv_handle* h, const char* k) {
    double v = 0.0;
    return mpv_get_property(h, k, MPV_FORMAT_DOUBLE, &v) < 0 ? 0.0 : v;
}

bool getFlag(mpv_handle* h, const char* k) {
    int v = 0;
    return mpv_get_property(h, k, MPV_FORMAT_FLAG, &v) >= 0 && v != 0;
}

std::string getStr(mpv_handle* h, const char* k) {
    char* v = nullptr;
    if (mpv_get_property(h, k, MPV_FORMAT_STRING, &v) < 0 || !v) return {};
    std::string out(v);
    mpv_free(v);
    return out;
}

void onRenderUpdate(void* ctx) { static_cast<MpvCore*>(ctx)->wakeup(); }
void onWakeup(void* ctx) { static_cast<MpvCore*>(ctx)->wakeup(); }

}  // namespace

MpvCore& MpvCore::instance() {
    static MpvCore inst;
    return inst;
}

MpvCore::~MpvCore() { shutdown(); }

void MpvCore::setFrameCallback(std::function<void()> cb) {
    std::lock_guard<std::mutex> lk(callbackMu_);
    frameCallback_ = std::move(cb);
}

void MpvCore::wakeup() {
    {
        std::lock_guard<std::mutex> lk(callbackMu_);
        if (!frameCallback_) return;
    }
    brls::sync([this]() {
        if (render_) (void)mpv_render_context_update(render_);
        // The owning PlayerActivity may have been destroyed between the mpv
        // callback and this UI-thread task. Read the callback on the UI thread
        // only, after checking it is still installed.
        std::function<void()> cb;
        {
            std::lock_guard<std::mutex> lk(callbackMu_);
            cb = frameCallback_;
        }
        if (cb) cb();
    });
}

bool MpvCore::init(std::string* error) {
    if (handle_) return true;

    std::setlocale(LC_NUMERIC, "C");
    handle_ = mpv_create();
    if (!handle_) {
        if (error) *error = "mpv_create() returned null";
        return false;
    }

    setOpt(handle_, "idle", "yes");
    setOpt(handle_, "terminal", "no");
    setOpt(handle_, "msg-level", "all=warn");
    setOpt(handle_, "osc", "no");
    setOpt(handle_, "osd-level", "0");
    setOpt(handle_, "audio-client-name", "kazuminx");
    // Keep the last decoded frame alive at EOF. With keep-open=no the video
    // chain/deko3d resources are torn down while VideoView is still rendering;
    // on Switch that could crash right as an episode finished. wiliwili uses
    // the same keep-open option on this platform.
    setOpt(handle_, "keep-open", "yes");

    // Switch deko3d + nvtegra hardware decode defaults (wiliwili proven).
    // If sdmc:/switch/KazumiNX/swdec.txt exists (e.g. emulator testing), start in swdec.
    bool useSwdec = false;
#if defined(__SWITCH__)
    if (FILE* f = std::fopen("sdmc:/switch/KazumiNX/swdec.txt", "rb")) {
        std::fclose(f);
        useSwdec = true;
    }
#endif
    setOpt(handle_, "hwdec", useSwdec ? "no" : "auto");
    setOpt(handle_, "vd-lavc-threads", "4");
    setOpt(handle_, "vd-lavc-dr", "no");

    setOpt(handle_, "cache", "yes");
    const int forwardMb = std::max(64, cacheBudgetMb_);
    const int backMb = std::max(32, cacheBudgetMb_ / 2);
    const std::string forwardOpt = std::to_string(forwardMb) + "MiB";
    const std::string backOpt = std::to_string(backMb) + "MiB";
    setOpt(handle_, "demuxer-max-bytes", forwardOpt.c_str());
    setOpt(handle_, "demuxer-max-back-bytes", backOpt.c_str());
    setOpt(handle_, "tls-ca-file", "romfs:/cacert.pem");
    setOpt(handle_, "tls-verify", "no");

    setOpt(handle_, "scale", "bilinear");
    setOpt(handle_, "dscale", "bilinear");
    setOpt(handle_, "dither", "no");

    const int rc = mpv_initialize(handle_);
    if (rc < 0) {
        if (error) *error = "mpv_initialize failed: " + mpvErr(rc);
        mpv_terminate_destroy(handle_);
        handle_ = nullptr;
        return false;
    }

    int advancedControl = 1;
#if defined(__SWITCH__)
    auto* vc = static_cast<brls::SwitchVideoContext*>(
        brls::Application::getPlatform()->getVideoContext());
    if (!vc) {
        if (error) *error = "SwitchVideoContext unavailable";
        shutdown();
        return false;
    }
    mpv_deko3d_init_params initParams{vc->getDeko3dDevice()};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_DEKO3D)},
        {MPV_RENDER_PARAM_DEKO3D_INIT_PARAMS, &initParams},
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advancedControl},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
#else
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advancedControl},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
#endif

    const int rrc = mpv_render_context_create(&render_, handle_, params);
    if (rrc < 0) {
        if (error) *error = "mpv_render_context_create failed: " + mpvErr(rrc);
        shutdown();
        return false;
    }

    mpv_request_log_messages(handle_, "warn");
    mpv_render_context_set_update_callback(render_, onRenderUpdate, this);
    mpv_set_wakeup_callback(handle_, onWakeup, this);

    running_ = true;
    eventThread_ = std::thread(&MpvCore::eventLoop, this);
    brls::Logger::info("MpvCore initialized (deko3d)");
    return true;
}

void MpvCore::eventLoop() {
    while (running_) {
        mpv_event* ev = mpv_wait_event(handle_, 0.25);
        if (!ev || ev->event_id == MPV_EVENT_NONE) continue;
        if (ev->event_id == MPV_EVENT_SHUTDOWN) break;
        if (ev->event_id == MPV_EVENT_END_FILE) {
            auto* end = static_cast<mpv_event_end_file*>(ev->data);
            if (end && end->reason == MPV_END_FILE_REASON_ERROR) {
                lastError_.store(end->error);
                brls::Logger::warning("mpv playback error: {}", mpvErr(end->error));
            } else if (end && end->reason == MPV_END_FILE_REASON_EOF) {
                brls::Logger::info("mpv playback ended eof");
            }
        } else if (ev->event_id == MPV_EVENT_LOG_MESSAGE) {
            auto* msg = static_cast<mpv_event_log_message*>(ev->data);
            if (msg && msg->text) {
                brls::Logger::warning("[mpv:{}] {}", msg->prefix ? msg->prefix : "-", msg->text);
            }
        }
    }
}

void MpvCore::shutdown() {
    running_ = false;
    if (eventThread_.joinable()) eventThread_.join();
    if (render_) {
        mpv_render_context_set_update_callback(render_, nullptr, nullptr);
        mpv_render_context_free(render_);
        render_ = nullptr;
    }
    if (handle_) {
        mpv_set_wakeup_callback(handle_, nullptr, nullptr);
        mpv_terminate_destroy(handle_);
        handle_ = nullptr;
    }
}

void MpvCore::play(const std::string& url,
                   const std::vector<std::pair<std::string, std::string>>& httpHeaders,
                   double startSec) {
    if (!handle_) return;
    lastError_.store(0);
    if (!httpHeaders.empty()) {
        std::string joined;
        for (const auto& [k, v] : httpHeaders) {
            std::string lk = k;
            for (char& c : lk) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (lk != "referer" && lk != "user-agent" && lk != "cookie" && lk != "origin") continue;
            if (v.find_first_of(",\"\r\n") != std::string::npos) continue;
            if (!joined.empty()) joined += ',';
            joined += k + ": " + v;
        }
        if (!joined.empty()) setOpt(handle_, "http-header-fields", joined.c_str());
    }
    if (startSec > 0.0) {
        char startBuf[32];
        std::snprintf(startBuf, sizeof(startBuf), "%.2f", startSec);
        setOpt(handle_, "start", startBuf);
    } else {
        setOpt(handle_, "start", "none");
    }
    const char* cmd[] = {"loadfile", url.c_str(), nullptr};
    mpv_command(handle_, cmd);
}

void MpvCore::addSubtitle(const std::string& path, const std::string& label,
                          const std::string& language) {
    if (!handle_ || path.empty()) return;
    const char* cmd[] = {"sub-add", path.c_str(), "select", label.c_str(),
                         language.c_str(), nullptr};
    const int rc = mpv_command(handle_, cmd);
    brls::Logger::info("mpv sub-add path={} label={} lang={} rc={}", path, label, language, rc);
}

void MpvCore::stop() {
    if (!handle_) return;
    const char* cmd[] = {"stop", nullptr};
    mpv_command(handle_, cmd);
}

void MpvCore::togglePause() {
    if (!handle_) return;
    const char* cmd[] = {"cycle", "pause", nullptr};
    mpv_command(handle_, cmd);
}

void MpvCore::seekBy(double seconds) {
    if (!handle_) return;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%+.1f", seconds);
    const char* cmd[] = {"seek", buf, "relative", nullptr};
    mpv_command(handle_, cmd);
}

void MpvCore::seekAbsolute(double seconds) {
    if (!handle_) return;
    if (seconds < 0.0) seconds = 0.0;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", seconds);
    const char* cmd[] = {"seek", buf, "absolute", nullptr};
    mpv_command(handle_, cmd);
}

void MpvCore::setSpeed(double speed) {
    if (!handle_) return;
    mpv_set_property(handle_, "speed", MPV_FORMAT_DOUBLE, &speed);
}

void MpvCore::adjustVolume(double delta) {
    if (!handle_) return;
    double volume = getDouble(handle_, "volume");
    volume = clampVolumePercent(volume + delta);
    mpv_set_property(handle_, "volume", MPV_FORMAT_DOUBLE, &volume);
}

void MpvCore::toggleMute() {
    if (!handle_) return;
    int muted = toggledMute(getFlag(handle_, "mute")) ? 1 : 0;
    mpv_set_property(handle_, "mute", MPV_FORMAT_FLAG, &muted);
}

void MpvCore::setVolume(double volume) {
    if (!handle_) return;
    volume = clampVolumePercent(volume);
    mpv_set_property(handle_, "volume", MPV_FORMAT_DOUBLE, &volume);
}

void MpvCore::setMuted(bool muted) {
    if (!handle_) return;
    int value = muted ? 1 : 0;
    mpv_set_property(handle_, "mute", MPV_FORMAT_FLAG, &value);
}

void MpvCore::setCacheBudgetMb(int megabytes) {
    cacheBudgetMb_ = std::max(0, megabytes);
    if (!handle_) return;
    const int forwardMb = std::max(64, cacheBudgetMb_);
    const int backMb = std::max(32, cacheBudgetMb_ / 2);
    const std::string forward = std::to_string(forwardMb) + "MiB";
    const std::string back = std::to_string(backMb) + "MiB";
    mpv_set_property_string(handle_, "demuxer-max-bytes", forward.c_str());
    mpv_set_property_string(handle_, "demuxer-max-back-bytes", back.c_str());
    brls::Logger::info("Mpv cache budget tier={}MB forward={}MiB back={}MiB", cacheBudgetMb_,
                       forwardMb, backMb);
}

PlayerStats MpvCore::stats() const {
    PlayerStats s;
    if (!handle_) return s;
    s.hwdec = getStr(handle_, "hwdec-current");
    s.videoCodec = getStr(handle_, "video-codec");
    s.droppedFrames = getInt(handle_, "decoder-frame-drop-count");
    s.voDroppedFrames = getInt(handle_, "vo-drop-frame-count");
    s.containerFps = getDouble(handle_, "container-fps");
    s.timePos = getDouble(handle_, "time-pos");
    s.duration = getDouble(handle_, "duration");
    s.cacheTime = getDouble(handle_, "demuxer-cache-time");
    s.cacheSpeed = static_cast<double>(getInt(handle_, "cache-speed"));
    if (s.cacheSpeed < 0.0) s.cacheSpeed = 0.0;
    s.cacheBufferingState = static_cast<int>(getInt(handle_, "cache-buffering-state"));
    s.pausedForCache = getFlag(handle_, "paused-for-cache");
    s.seeking = getFlag(handle_, "seeking");
    s.paused = getFlag(handle_, "pause");
    s.eof = getFlag(handle_, "eof-reached");
    s.speed = getDouble(handle_, "speed");
    if (s.speed <= 0.0) s.speed = 1.0;
    s.volume = getDouble(handle_, "volume");
    s.muted = getFlag(handle_, "mute");
    return s;
}

void MpvCore::renderFrame() {
    if (!render_) return;
#if defined(__SWITCH__)
    auto* vc = static_cast<brls::SwitchVideoContext*>(
        brls::Application::getPlatform()->getVideoContext());
    if (!vc) return;
    fbo_.tex = vc->getFramebuffer();
    fbo_.w = static_cast<int>(brls::Application::windowWidth);
    fbo_.h = static_cast<int>(brls::Application::windowHeight);
    vc->queueSignalFence(&readyFence_);
    vc->queueFlush();
    mpv_render_context_render(render_, renderParams_);
    vc->queueWaitFence(&doneFence_);
    mpv_render_context_report_swap(render_);
#endif
}

}  // namespace kazumi
