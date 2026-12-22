#include "view/danmaku_overlay.hpp"
#include "view/color_emoji_atlas.hpp"

#include <borealis.hpp>
#include <borealis/core/color_emoji_text.hpp>

#include <algorithm>
#include <cmath>

#include "core/color_emoji_table.hpp"

namespace kazumi {
namespace {

constexpr int kMaxTracks = 12;
constexpr size_t kMaxOnScreen = 120;
constexpr float kFontSize = 26.0f;
constexpr float kLineHeight = 34.0f;
constexpr double kScrollDuration = 8.5;
constexpr double kFixedDuration = 4.0;
constexpr float kColorEmojiScale = 1.08f;
constexpr float kColorEmojiAdvance = 1.15f;

// Mixed-run measurement shares the presentation-aware, longest-sequence parser
// with borealis Label. Ordinary chunks keep the existing nvgTextBounds metrics;
// every color unit (single emoji or ZWJ/flag/skin-tone sequence) has one cell.
float measureMessage(NVGcontext* vg, const std::string& msg, float fontSize) {
    auto& emoji = brls::ColorEmojiText::instance();
    if (!ColorEmojiAtlas::instance().ready() || !emoji.ready()) {
        float bounds[4] = {0, 0, 0, 0};
        nvgTextBounds(vg, 0, 0, msg.c_str(), nullptr, bounds);
        return bounds[2] - bounds[0];
    }
    float total = 0.0f;
    size_t i = 0;
    while (i < msg.size()) {
        const auto unit = emoji.nextUnit(msg, i);
        if (unit.end <= i) break;
        if (unit.color) {
            total += fontSize * kColorEmojiAdvance;
            i = unit.end;
            continue;
        }
        const size_t start = i;
        i = unit.end;
        while (i < msg.size()) {
            const auto run = emoji.nextUnit(msg, i);
            if (run.color || run.end <= i) break;
            i = run.end;
        }
        total += nvgTextBounds(vg, 0, 0, msg.data() + start, msg.data() + i, nullptr);
    }
    return total;
}

void drawColorSprite(NVGcontext* vg, int index, float px, float py, float fontSize,
                     float alpha, bool shadow = false) {
    const auto& atlas = ColorEmojiAtlas::instance();
    const int cols = color_emoji::kColumns;
    const int cell = shadow ? atlas.shadowCellSize() : color_emoji::kCellSize;
    const int imageWidth = shadow ? atlas.shadowWidth() : atlas.width();
    const int imageHeight = shadow ? atlas.shadowHeight() : atlas.height();
    if (index < 0 || !atlas.ready() || imageWidth <= 0 || imageHeight <= 0 ||
        imageWidth != cols * cell || imageHeight % cell != 0) return;
    const float size = fontSize * kColorEmojiScale;
    const int col = index % cols;
    const int row = index / cols;
    // nvgImagePattern maps the whole atlas into the (ox,oy)-(ex,ey) rectangle.
    // Offset the atlas origin so this cell's square lands exactly at (px,py).
    const float ox = px - static_cast<float>(col) * size;
    const float oy = py - static_cast<float>(row) * size;
    // NanoVG's implementation takes the pattern's top-left plus the full
    // scaled image width/height (the header's ex/ey wording is historical).
    const int image = shadow ? atlas.shadowImage() : atlas.image();
    if (image <= 0) return;
    const int rows = imageHeight / cell;
    const NVGpaint paint = nvgImagePattern(vg, ox, oy, cols * size, rows * size, 0.0f,
                                           image, alpha);
    nvgBeginPath(vg);
    nvgRect(vg, px, py, size, size);
    nvgFillPaint(vg, paint);
    nvgFill(vg);
}

// Draws normal text with the caller's fill color, replacing atlas-covered
// codepoints with full-color sprites. shadowPass uses black offset text plus a
// subtle rounded backing behind colorful glyphs.
void drawMessage(NVGcontext* vg, const std::string& msg, float drawX, float drawY,
                 float fontSize, unsigned char r, unsigned char g, unsigned char b,
                 float alphaScale, bool shadowPass) {
    auto& emoji = brls::ColorEmojiText::instance();
    if (!ColorEmojiAtlas::instance().ready() || !emoji.ready()) {
        const int shadowAlpha = static_cast<int>(190.0f * alphaScale + 0.5f);
        const int textAlpha = static_cast<int>(235.0f * alphaScale + 0.5f);
        if (shadowPass) {
            nvgFillColor(vg, nvgRGBA(0, 0, 0, static_cast<unsigned char>(shadowAlpha)));
            nvgText(vg, drawX + 1.5f, drawY + 1.5f, msg.c_str(), nullptr);
        } else {
            nvgFillColor(vg, nvgRGBA(r, g, b, static_cast<unsigned char>(textAlpha)));
            nvgText(vg, drawX, drawY, msg.c_str(), nullptr);
        }
        return;
    }
    const float size = fontSize * kColorEmojiScale;
    const float emojiAdvance = fontSize * kColorEmojiAdvance;
    const float emojiY = drawY + (fontSize - size) * 0.5f;
    const int shadowAlpha = static_cast<int>(190.0f * alphaScale + 0.5f);
    const int textAlpha = static_cast<int>(235.0f * alphaScale + 0.5f);
    float cursor = drawX;
    size_t i = 0;
    while (i < msg.size()) {
        const auto unit = emoji.nextUnit(msg, i);
        if (unit.end <= i) break;
        if (unit.color) {
            if (shadowPass) {
                // Shape-accurate alpha-silhouette shadow (not a visible box).
                drawColorSprite(vg, unit.index, cursor + 1.5f, emojiY + 1.5f, fontSize,
                                alphaScale, true);
            } else {
                drawColorSprite(vg, unit.index, cursor, emojiY, fontSize, alphaScale);
            }
            cursor += emojiAdvance;
            i = unit.end;
            continue;
        }
        const size_t start = i;
        i = unit.end;
        while (i < msg.size()) {
            const auto run = emoji.nextUnit(msg, i);
            if (run.color || run.end <= i) break;
            i = run.end;
        }
        const std::string chunk = msg.substr(start, i - start);
        if (shadowPass) {
            nvgFillColor(vg, nvgRGBA(0, 0, 0, static_cast<unsigned char>(shadowAlpha)));
            nvgText(vg, cursor + 1.5f, drawY + 1.5f, chunk.c_str(), nullptr);
        } else {
            nvgFillColor(vg, nvgRGBA(r, g, b, static_cast<unsigned char>(textAlpha)));
            nvgText(vg, cursor, drawY, chunk.c_str(), nullptr);
        }
        cursor += nvgTextBounds(vg, 0, 0, chunk.c_str(), nullptr, nullptr);
    }
}

}  // namespace

void DanmakuOverlay::setEntries(std::vector<DanmakuEntry> entries) {
    std::lock_guard<std::mutex> lk(mutex_);
    entries_ = std::move(entries);
    active_.clear();
    nextIndex_ = 0;
    lastTime_ = -1.0;
}

void DanmakuOverlay::clear() {
    std::lock_guard<std::mutex> lk(mutex_);
    entries_.clear();
    active_.clear();
    nextIndex_ = 0;
    lastTime_ = -1.0;
}

void DanmakuOverlay::setOpacity(float opacity) {
    if (opacity < 0.0f) opacity = 0.0f;
    if (opacity > 1.0f) opacity = 1.0f;
    std::lock_guard<std::mutex> lk(mutex_);
    opacity_ = opacity;
}

void DanmakuOverlay::setSpeedScale(float scale) {
    if (scale <= 0.0f) return;
    std::lock_guard<std::mutex> lk(mutex_);
    speedScale_ = scale;
}

void DanmakuOverlay::setFontScale(float scale) {
    if (scale <= 0.0f) return;
    std::lock_guard<std::mutex> lk(mutex_);
    fontScale_ = scale;
}

void DanmakuOverlay::setAreaRatio(float ratio) {
    if (ratio <= 0.0f) return;
    if (ratio > 1.0f) ratio = 1.0f;
    std::lock_guard<std::mutex> lk(mutex_);
    areaRatio_ = ratio;
}

size_t DanmakuOverlay::totalCount() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return entries_.size();
}

void DanmakuOverlay::resetCursorForTime(double videoTimeSec) {
    active_.clear();
    auto it = std::lower_bound(
        entries_.begin(), entries_.end(), videoTimeSec,
        [](const DanmakuEntry& e, double t) { return e.time < t; });
    nextIndex_ = static_cast<size_t>(it - entries_.begin());
}

void DanmakuOverlay::draw(NVGcontext* vg, float x, float y, float width, float height,
                          double videoTimeSec, bool /*paused*/, float bottomInset,
                          float alphaScale, float topInset) {
    if (!enabled_ || !vg || width <= 0.0f || height <= 0.0f) return;

    std::lock_guard<std::mutex> lk(mutex_);
    if (entries_.empty()) return;

    // Detect seek backward or large forward jump
    if (lastTime_ < 0.0 || videoTimeSec < lastTime_ - 0.5 || videoTimeSec > lastTime_ + 3.0) {
        resetCursorForTime(videoTimeSec);
    }
    lastTime_ = videoTimeSec;

    nvgSave(vg);
    // When the bottom OSD panel is visible, avoid it: clip scrolling/fixed
    // lanes above the panel and dim the overlay so controls stay readable.
    if (topInset < 0.0f) topInset = 0.0f;
    if (bottomInset < 0.0f) bottomInset = 0.0f;
    if (topInset + bottomInset >= height) {
        topInset = bottomInset = 0.0f;
    }
    if (topInset > 0.0f || bottomInset > 0.0f) {
        nvgScissor(vg, x, y + topInset, width, height - topInset - bottomInset);
    }
    alphaScale *= opacity_;
    if (alphaScale < 0.0f) alphaScale = 0.0f;
    if (alphaScale > 1.0f) alphaScale = 1.0f;
    const float fontSize = kFontSize * fontScale_;
    const float lineHeight = kLineHeight * fontScale_;
    nvgFontSize(vg, fontSize);
    int fontId = brls::Application::getFont(brls::FONT_CHINESE_SIMPLIFIED);
    if (fontId == brls::FONT_INVALID) {
        fontId = brls::Application::getFont(brls::FONT_REGULAR);
    }
    nvgFontFaceId(vg, fontId);
    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);

    // Expire finished items
    active_.erase(
        std::remove_if(active_.begin(), active_.end(),
                       [videoTimeSec](const ActiveItem& item) {
                           return videoTimeSec > item.startTime + item.duration;
                       }),
        active_.end());

    // Emit due entries with simple track occupancy tracking
    const float usableHeight = height - topInset - bottomInset;
    const int tracks = std::max(1, std::min(kMaxTracks, static_cast<int>((usableHeight * areaRatio_) / lineHeight)));
    while (nextIndex_ < entries_.size() && entries_[nextIndex_].time <= videoTimeSec) {
        if (active_.size() >= kMaxOnScreen) {
            ++nextIndex_;
            continue;
        }
        const auto& e = entries_[nextIndex_++];
        const float tw = measureMessage(vg, e.message, fontSize);

        int chosenTrack = static_cast<int>(active_.size()) % tracks;
        for (int t = 0; t < tracks; ++t) {
            bool busy = false;
            for (const auto& a : active_) {
                if (a.track != t || a.entry.type != e.type) continue;
                if (e.type == 1) {
                    const double elapsed = videoTimeSec - a.startTime;
                    const float progress = static_cast<float>(elapsed / a.duration);
                    const float rightEdge = width - progress * (width + a.textWidth) + a.textWidth;
                    if (rightEdge > width - 24.0f) {
                        busy = true;
                        break;
                    }
                } else {
                    busy = true;
                    break;
                }
            }
            if (!busy) {
                chosenTrack = t;
                break;
            }
        }

        ActiveItem item;
        item.entry = e;
        item.track = chosenTrack;
        item.textWidth = tw;
        item.startTime = e.time;
        item.duration = ((e.type == 1) ? kScrollDuration : kFixedDuration) / speedScale_;
        active_.push_back(std::move(item));
    }

    // Render all active items with drop shadow for readability
    for (const auto& item : active_) {
        const double elapsed = videoTimeSec - item.startTime;
        if (elapsed < 0.0 || elapsed > item.duration) continue;

        float drawX = x;
        float drawY = y + topInset + 12.0f + static_cast<float>(item.track) * lineHeight;
        if (item.entry.type == 1) {
            const float progress = static_cast<float>(elapsed / item.duration);
            drawX = x + width - progress * (width + item.textWidth);
        } else if (item.entry.type == 4) {
            drawX = x + (width - item.textWidth) * 0.5f;
            drawY = y + height - bottomInset - 60.0f -
                    static_cast<float>(item.track) * lineHeight;
        } else {
            drawX = x + (width - item.textWidth) * 0.5f;
        }

        const unsigned char r = static_cast<unsigned char>((item.entry.colorRgb >> 16) & 0xFF);
        const unsigned char g = static_cast<unsigned char>((item.entry.colorRgb >> 8) & 0xFF);
        const unsigned char b = static_cast<unsigned char>(item.entry.colorRgb & 0xFF);

        drawMessage(vg, item.entry.message, drawX, drawY, fontSize, r, g, b,
                    alphaScale, true);
        drawMessage(vg, item.entry.message, drawX, drawY, fontSize, r, g, b,
                    alphaScale, false);
    }

    nvgRestore(vg);
}

}  // namespace kazumi
