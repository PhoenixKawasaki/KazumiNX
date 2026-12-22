#pragma once

#include <nanovg.h>

namespace kazumi {

// Optional full-color emoji sprite atlas for Label and danmaku. Cells hold
// single codepoints and GSUB-derived composite emoji sequences; other text
// continues to use the NanoVG font chain (including monochrome Noto Emoji).
class ColorEmojiAtlas {
public:
    static ColorEmojiAtlas& instance();

    bool load(NVGcontext* vg);
    bool ready() const { return image_ > 0; }
    int image() const { return image_; }
    int shadowImage() const { return shadowImage_; }
    int width() const { return width_; }
    int height() const { return height_; }
    int shadowWidth() const { return shadowWidth_; }
    int shadowHeight() const { return shadowHeight_; }
    int shadowCellSize() const { return shadowCellSize_; }

private:
    ColorEmojiAtlas() = default;
    NVGcontext* vg_ = nullptr;
    int image_ = -1;
    int shadowImage_ = -1;
    int width_ = 0;
    int height_ = 0;
    int shadowWidth_ = 0;
    int shadowHeight_ = 0;
    int shadowCellSize_ = 0;
};

}  // namespace kazumi
