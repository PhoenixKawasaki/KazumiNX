/*
    Optional full-color emoji sprite runs for Borealis Label / NanoVG text.
    KazumiNX registers a pre-rasterized, open-licensed RGBA atlas at startup.
*/
#pragma once

#include <borealis/extern/nanovg/nanovg.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace brls
{

class ColorEmojiText
{
  public:
    struct Unit
    {
        size_t begin = 0;
        size_t end  = 0;
        uint32_t codepoint = 0;
        int index    = -1;
        bool color   = false;
    };

    struct LineMetrics
    {
        float width       = 0.0f;
        bool hasColor     = false;
    };

    static ColorEmojiText& instance();

    // The codepoint and text-default tables must stay alive for the process
    // lifetime (KazumiNX passes constexpr arrays from its generated header).
    void setAtlas(NVGcontext* vg, int image, int width, int height, int cellSize, int columns,
        const uint32_t* codepoints, size_t codepointCount,
        const uint32_t* textDefault, size_t textDefaultCount);
    // Optional GSUB-derived multi-codepoint atlas table. Keys are normalized
    // by removing VS16/VS15; longest prefix match is resolved by nextUnit().
    void setSequences(const uint32_t* codepoints, const uint8_t* lengths,
        const uint32_t* atlasIndices, size_t count);
    void clearAtlas();

    bool ready() const { return vg_ != nullptr && image_ > 0 && cellSize_ > 0 && columns_ > 0; }
    int indexOf(uint32_t codepoint) const;
    bool isTextDefault(uint32_t codepoint) const;
    bool containsEmoji(std::string_view text) const;

    // Splits one grapheme-ish unit. A text-default atlas glyph is color only
    // with VS16; default-color glyphs are color unless followed by VS15.
    Unit nextUnit(std::string_view text, size_t pos) const;

    // Expects the NVG font size/face/quality to be set by the caller.
    LineMetrics measureLine(NVGcontext* vg, std::string_view text, float fontSize) const;

    // Draws text starting at leftX on baselineY. Ordinary runs keep the
    // caller's font/fill color; atlas glyphs ignore fill RGB and use its alpha.
    float drawLine(NVGcontext* vg, std::string_view text, float leftX, float baselineY,
        float fontSize, NVGcolor color) const;

    // Greedy emoji-aware line breaking; used only for Labels that actually
    // contain color emoji. Pure text keeps NanoVG's original nvgTextBox path.
    std::vector<std::string> wrapLines(
        NVGcontext* vg, std::string_view text, float fontSize, float maxWidth) const;

  private:
    ColorEmojiText() = default;
    struct TrieNode
    {
        std::vector<std::pair<uint32_t, int>> children;
        int terminal = -1;
    };
    void buildTrie();

    NVGcontext* vg_      = nullptr;
    int image_           = -1;
    int width_           = 0;
    int height_          = 0;
    int cellSize_        = 0;
    int columns_         = 0;
    const uint32_t* codepoints_ = nullptr;
    size_t codepointCount_ = 0;
    const uint32_t* textDefault_ = nullptr;
    size_t textDefaultCount_ = 0;
    std::vector<uint32_t> sequenceCodepoints_;
    std::vector<TrieNode> trie_;
    int maxSequenceLength_ = 1;
};

} // namespace brls
