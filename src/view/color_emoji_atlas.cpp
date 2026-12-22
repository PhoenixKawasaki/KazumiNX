#include "view/color_emoji_atlas.hpp"

#include <borealis.hpp>
#include <borealis/core/color_emoji_text.hpp>

#include "core/color_emoji_table.hpp"
#include "core/color_emoji_presentation.hpp"
#include "core/color_emoji_sequences.hpp"

namespace kazumi {

ColorEmojiAtlas& ColorEmojiAtlas::instance() {
    static ColorEmojiAtlas inst;
    return inst;
}

bool ColorEmojiAtlas::load(NVGcontext* vg) {
    if (!vg) return false;
    if (image_ > 0 && vg_ == vg) return true;
    // PNG is RGBA; stb_image decodes it once at startup and NanoVG uploads it
    // through the same deko3d texture path used by other images.
    const int image = nvgCreateImage(vg, "romfs:/emoji_color/noto_color_emoji_48.png", 0);
    if (image <= 0) return false;
    int w = 0, h = 0;
    nvgImageSize(vg, image, &w, &h);
    if (w <= 0 || h <= 0 || w % color_emoji::kCellSize != 0 || h % color_emoji::kCellSize != 0) {
        nvgDeleteImage(vg, image);
        return false;
    }
    // Danmaku shadow is a soft silhouette; half-resolution alpha keeps the
    // 4,032-slot (3,984 used) composite atlas to roughly 9 MiB instead of 37 MiB.
    constexpr int kShadowCell = 24;
    const int shadow = nvgCreateImage(vg, "romfs:/emoji_color/noto_color_emoji_shadow_24.png", 0);
    int sw = 0, sh = 0;
    if (shadow > 0) {
        nvgImageSize(vg, shadow, &sw, &sh);
        if (sw <= 0 || sh <= 0 || sw % kShadowCell != 0 || sh % kShadowCell != 0) {
            nvgDeleteImage(vg, shadow);
            sw = sh = 0;
        }
    }
    vg_ = vg;
    image_ = image;
    shadowImage_ = sw > 0 ? shadow : -1;
    width_ = w;
    height_ = h;
    shadowWidth_ = sw;
    shadowHeight_ = sh;
    shadowCellSize_ = kShadowCell;
    // Generic Borealis color text path used by Label (global UI). Danmaku
    // keeps its own shadowed drawing path but uses the same atlas.
    brls::ColorEmojiText::instance().setAtlas(
        vg, image, w, h, color_emoji::kCellSize, color_emoji::kColumns,
        color_emoji::kCodepoints,
        sizeof(color_emoji::kCodepoints) / sizeof(color_emoji::kCodepoints[0]),
        color_emoji::kTextDefaultCodepoints,
        sizeof(color_emoji::kTextDefaultCodepoints) /
            sizeof(color_emoji::kTextDefaultCodepoints[0]));
    brls::ColorEmojiText::instance().setSequences(
        color_emoji::kSequenceCodepoints, color_emoji::kSequenceLengths,
        color_emoji::kSequenceAtlasIndex,
        sizeof(color_emoji::kSequenceLengths) / sizeof(color_emoji::kSequenceLengths[0]));
    return true;
}

}  // namespace kazumi
