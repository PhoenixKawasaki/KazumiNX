#pragma once

#include <borealis.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

#include "core/cover_cache.hpp"

namespace kazumi {

class CoverImage : public brls::Image {
public:
    CoverImage() = default;
    ~CoverImage() override { *alive_ = false; }

    [[nodiscard]] std::shared_ptr<std::atomic<bool>> aliveToken() const { return alive_; }

private:
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

// Dedicated async cover image loader with bounded cache and automatic mirror fallback.
class ImageLoader {
public:
    static ImageLoader& instance();

    void load(brls::Image* target, const std::string& url,
              std::shared_ptr<std::atomic<bool>> alive);
    void load(CoverImage* target, const std::string& url,
              std::shared_ptr<std::atomic<bool>> alive) {
        if (!target || !alive || !*alive) return;
        load(static_cast<brls::Image*>(target), url, target->aliveToken());
    }
    void shutdown();
    void setCacheCapacityMb(int megabytes);

private:
    struct Task {
        brls::Image* target = nullptr;
        std::string url;
        std::shared_ptr<std::atomic<bool>> alive;
    };

    ImageLoader() = default;
    ~ImageLoader() { shutdown(); }

    void workerLoop();
    bool downloadImage(const std::string& url, std::vector<uint8_t>& out, std::string& err);
    bool diskGet(const std::string& url, std::vector<uint8_t>& out);
    void diskPut(const std::string& url, const std::vector<uint8_t>& bytes);
    void diskTrim();

    std::mutex mu_;
    std::condition_variable cv_;
    std::queue<Task> queue_;
    std::thread thread_;
    bool started_ = false;
    bool stopping_ = false;

    ByteCoverCache cache_;
    size_t diskCacheLimitBytes_ = 50ull * 1024ull * 1024ull;
    size_t diskCacheUsedBytes_ = 0;
    bool diskCacheScanned_ = false;
    std::atomic<int> preferredRoute_{0};
};

}  // namespace kazumi
