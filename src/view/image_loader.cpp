#include "view/image_loader.hpp"

#include "core/bangumi.hpp"
#include "core/curl_http.hpp"
#include "core/ech_client.hpp"
#include "core/image_accel.hpp"

namespace kazumi {
namespace {
constexpr size_t kMaxImageBytes = 2 * 1024 * 1024;
bool isSupportedImageBytes(const std::string& body) {
    if (body.size() < 4) return false;
    const auto b0 = static_cast<unsigned char>(body[0]);
    const auto b1 = static_cast<unsigned char>(body[1]);
    const auto b2 = static_cast<unsigned char>(body[2]);
    const auto b3 = static_cast<unsigned char>(body[3]);
    // JPEG (FF D8 FF) or PNG (89 50 4E 47)
    if (b0 == 0xFF && b1 == 0xD8 && b2 == 0xFF) return true;
    if (b0 == 0x89 && b1 == 0x50 && b2 == 0x4E && b3 == 0x47) return true;
    return false;
}

}  // namespace

ImageLoader& ImageLoader::instance() {
    static ImageLoader inst;
    return inst;
}

void ImageLoader::setCacheCapacityMb(int megabytes) {
    if (megabytes < 0) megabytes = 0;
    std::lock_guard<std::mutex> lk(mu_);
    cache_.setCapacityBytes(static_cast<size_t>(megabytes) * 1024ull * 1024ull);
    brls::Logger::info("Cover memory cache capacity={}MB entries={} used={}B", megabytes,
                       cache_.size(), cache_.usedBytes());
}

void ImageLoader::shutdown() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stopping_ = true;
        // Pending downloads belong to views that are going away with the app.
        // Drop them instead of draining a long queue of network timeouts
        // during shutdown (only the already-running download is joined).
        while (!queue_.empty()) queue_.pop();
    }
    cv_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void ImageLoader::load(brls::Image* target, const std::string& url,
                       std::shared_ptr<std::atomic<bool>> alive) {
    if (!target || url.empty() || !alive || !*alive) return;

    {
        std::lock_guard<std::mutex> lk(mu_);
        std::vector<uint8_t> cached;
        if (cache_.get(url, cached)) {
            brls::Logger::info("ImageLoader cache hit url={}", url);
            target->setImageFromMem(cached.data(), static_cast<int>(cached.size()));
            return;
        }
        if (stopping_) return;
        if (!started_) {
            started_ = true;
            thread_ = std::thread(&ImageLoader::workerLoop, this);
        }
        queue_.push(Task{target, url, std::move(alive)});
    }
    cv_.notify_one();
}

bool ImageLoader::downloadImage(const std::string& url, std::vector<uint8_t>& out, std::string& err) {
    // ECH 直传（档位 = ech 且为 CF 托管 bgm 路由）；失败继续走 curl 镜像/直连回退链
    if (imageAcceleration() == ImageAcceleration::Ech && EchClient::eligibleHost(url)) {
        std::vector<std::pair<std::string, std::string>> echHeaders = {
            {"Accept", "image/jpeg,image/png,*/*;q=0.5"},
        };
        if (url.find("bgm.tv/") != std::string::npos &&
            url.find("i0.wp.com/") == std::string::npos &&
            url.find("wsrv.nl/") == std::string::npos &&
            url.find("weserv.nl/") == std::string::npos) {
            echHeaders.emplace_back("Referer", "https://bgm.tv/");
        }
        auto resp = EchClient::get(url, echHeaders, 14);
        if (resp.ok && !resp.body.empty() && resp.body.size() <= kMaxImageBytes &&
            isSupportedImageBytes(resp.body)) {
            out.assign(resp.body.begin(), resp.body.end());
            brls::Logger::info("ImageLoader ech route ok url={} bytes={} ech_accepted={}", url,
                               resp.body.size(), resp.echAccepted ? 1 : 0);
            return true;
        }
        err = resp.ok ? "ech: unsupported image" : ("ech: " + resp.error);
        brls::Logger::warning("ImageLoader ech route failed url={} err={}", url, err);
        // 落到下方 curl 回退链
    }

    CurlHttpClient http;
    HttpRequest req;
    req.url = url;
    req.timeoutSec = 6;
    req.headers = {
        {"Accept", "image/jpeg,image/png,*/*;q=0.5"},
    };
    if (url.find("bgm.tv/") != std::string::npos &&
        url.find("i0.wp.com/") == std::string::npos &&
        url.find("wsrv.nl/") == std::string::npos &&
        url.find("weserv.nl/") == std::string::npos) {
        req.headers.emplace_back("Referer", "https://bgm.tv/");
    }
    auto resp = http.send(req);
    if (!resp.ok()) {
        err = resp.error.empty() ? ("HTTP " + std::to_string(resp.statusCode)) : resp.error;
        return false;
    }
    if (resp.body.empty() || resp.body.size() > kMaxImageBytes) {
        err = "invalid image size";
        return false;
    }
    if (!isSupportedImageBytes(resp.body)) {
        err = "unsupported image format";
        return false;
    }
    out.assign(resp.body.begin(), resp.body.end());
    return true;
}

void ImageLoader::workerLoop() {
    while (true) {
        Task task;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [this]() { return stopping_ || !queue_.empty(); });
            if (stopping_ && queue_.empty()) return;
            task = std::move(queue_.front());
            queue_.pop();
        }
        if (!task.alive || !*task.alive) {
            brls::Logger::info("Cover skipped after view change url={}", task.url);
            continue;
        }

        // Re-check cache in case duplicate URLs were queued
        {
            std::lock_guard<std::mutex> lk(mu_);
            std::vector<uint8_t> cached;
            if (cache_.get(task.url, cached)) {
                brls::Logger::info("ImageLoader cache hit url={}", task.url);
                auto bytes = std::move(cached);
                brls::sync([t = task.target, a = task.alive, url = task.url,
                            bytes = std::move(bytes)]() {
                    if (!*a) {
                        brls::Logger::info("Cover skipped after view change url={}", url);
                        return;
                    }
                    if (!t || bytes.empty()) return;
                    t->setImageFromMem(bytes.data(), static_cast<int>(bytes.size()));
                });
                continue;
            }
        }

        brls::Logger::info("ImageLoader fetch url={}", task.url);
        const auto candidates = BangumiApi::imageCandidateUrls(task.url);
        const int n = static_cast<int>(candidates.size());
        const int startIdx = (n > 0) ? (preferredRoute_.load() % n) : 0;

        std::vector<uint8_t> bytes;
        std::string allErrs;
        bool ok = false;

        for (int offset = 0; offset < n; ++offset) {
            const int idx = (startIdx + offset) % n;
            std::string err;
            if (downloadImage(candidates[static_cast<size_t>(idx)], bytes, err)) {
                ok = true;
                if (idx != preferredRoute_.load()) {
                    preferredRoute_.store(idx);
                    brls::Logger::info("ImageLoader switched to route #{} ({})", idx,
                                       candidates[static_cast<size_t>(idx)]);
                }
                break;
            }
            if (!allErrs.empty()) allErrs += " | ";
            allErrs += "#" + std::to_string(idx) + ":" + err;
        }

        if (!ok) {
            brls::Logger::warning("ImageLoader failed url={} errs=[{}]", task.url, allErrs);
            continue;
        }

        {
            std::lock_guard<std::mutex> lk(mu_);
            cache_.put(task.url, bytes);
        }

        brls::sync([t = task.target, a = task.alive, url = task.url,
                    bytes = std::move(bytes)]() {
            if (!*a) {
                brls::Logger::info("Cover skipped after view change url={}", url);
                return;
            }
            if (!t || bytes.empty()) return;
            t->setImageFromMem(bytes.data(), static_cast<int>(bytes.size()));
        });
    }
}

bool isSupportedImageBytes(const std::string& body) {
    if (body.size() < 4) return false;
    const auto b0 = static_cast<unsigned char>(body[0]);
    const auto b1 = static_cast<unsigned char>(body[1]);
    const auto b2 = static_cast<unsigned char>(body[2]);
    const auto b3 = static_cast<unsigned char>(body[3]);
    // JPEG (FF D8 FF) or PNG (89 50 4E 47)
    if (b0 == 0xFF && b1 == 0xD8 && b2 == 0xFF) return true;
    if (b0 == 0x89 && b1 == 0x50 && b2 == 0x4E && b3 == 0x47) return true;
    return false;
}

}  // namespace kazumi
