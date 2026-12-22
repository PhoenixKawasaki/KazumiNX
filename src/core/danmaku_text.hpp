#pragma once

#include <string>

namespace kazumi {

// Set true only after the bundled Noto Emoji fallback was successfully loaded
// and attached to the NanoVG CJK font. When false, emoji/pictographs are
// stripped so they cannot turn into .notdef boxes on a missing-font fallback.
void setDanmakuEmojiFontAvailable(bool available);
void setDanmakuColorEmojiAvailable(bool available);

// Removes code points that cannot be drawn by the single CJK shared font used
// by the NanoVG danmaku overlay. Without the bundled emoji fallback this drops
// non-BMP characters and pictographs; with it, glyphs present in the bundled
// Noto Emoji cmap are preserved. Format/joiner controls are always removed.
// Applied after Traditional -> Simplified conversion, before dedupe/sort.
std::string sanitizeDanmakuText(const std::string& utf8);

}  // namespace kazumi
