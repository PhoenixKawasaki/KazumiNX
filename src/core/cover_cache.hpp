#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <deque>
#include <string>
#include <vector>

namespace kazumi {

// 封面内存缓存：FIFO 容量淘汰（超容量时逐出最早写入的条目）。
// 纯 STL、host 可单测（容量/淘汰顺序/键值正确性）。
// 语义说明：命中不提升顺序（先入先出，非 LRU）；条目仅存解码成功的内容。
class CoverCache {
public:
    explicit CoverCache(size_t capacity = 64) : capacity_(capacity ? capacity : 1) {}

    // 命中返回 true 并拷出字节；未命中返回 false（顺序不变）。
    bool get(const std::string& url, std::vector<uint8_t>& out) const {
        auto it = map_.find(url);
        if (it == map_.end()) return false;
        out = it->second;
        return true;
    }

    // 写入；若 URL 已存在则覆盖且不改变淘汰顺序；超容量逐出最早写入项。
    void put(const std::string& url, const std::vector<uint8_t>& bytes) {
        if (bytes.empty()) return;
        auto it = map_.find(url);
        if (it != map_.end()) {
            it->second = bytes;
            return;
        }
        while (map_.size() >= capacity_) {
            const std::string& oldest = order_.front();
            map_.erase(oldest);
            order_.erase(order_.begin());
        }
        map_.emplace(url, bytes);
        order_.push_back(url);
    }

    [[nodiscard]] size_t size() const { return map_.size(); }
    [[nodiscard]] size_t capacity() const { return capacity_; }

private:
    size_t capacity_;
    std::map<std::string, std::vector<uint8_t>> map_;
    std::vector<std::string> order_;
};

// Configurable byte-bounded FIFO cache used by ImageLoader. Capacity is a
// strict upper bound including only cached encoded image bytes; 0 disables
// caching. Resizing evicts oldest entries immediately.
class ByteCoverCache {
public:
    explicit ByteCoverCache(size_t capacityBytes = 50ull * 1024ull * 1024ull)
        : capacityBytes_(capacityBytes) {}

    bool get(const std::string& url, std::vector<uint8_t>& out) const {
        auto it = entries_.find(url);
        if (it == entries_.end()) return false;
        out = it->second;
        return true;
    }

    void put(const std::string& url, const std::vector<uint8_t>& bytes) {
        if (bytes.empty()) return;
        auto old = entries_.find(url);
        if (old != entries_.end()) {
            usedBytes_ -= old->second.size();
            entries_.erase(old);
            for (auto it = order_.begin(); it != order_.end(); ++it) {
                if (*it == url) { order_.erase(it); break; }
            }
        }
        if (capacityBytes_ == 0 || bytes.size() > capacityBytes_) {
            evictToFit(0);
            return;
        }
        evictToFit(bytes.size());
        entries_.emplace(url, bytes);
        order_.push_back(url);
        usedBytes_ += bytes.size();
    }

    void setCapacityBytes(size_t bytes) {
        capacityBytes_ = bytes;
        evictToFit(0);
    }

    [[nodiscard]] size_t size() const { return entries_.size(); }
    [[nodiscard]] size_t capacityBytes() const { return capacityBytes_; }
    [[nodiscard]] size_t usedBytes() const { return usedBytes_; }

private:
    void evictToFit(size_t incoming) {
        while (!order_.empty() && (capacityBytes_ == 0 ||
               incoming > capacityBytes_ || usedBytes_ > capacityBytes_ - incoming)) {
            const std::string& oldest = order_.front();
            auto it = entries_.find(oldest);
            if (it != entries_.end()) {
                usedBytes_ -= it->second.size();
                entries_.erase(it);
            }
            order_.pop_front();
        }
    }

    size_t capacityBytes_ = 0;
    size_t usedBytes_ = 0;
    std::map<std::string, std::vector<uint8_t>> entries_;
    std::deque<std::string> order_;
};

}  // namespace kazumi
