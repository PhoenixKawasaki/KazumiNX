#include <borealis/core/color_emoji_text.hpp>

#include <algorithm>

namespace brls
{
namespace
{

constexpr float kSpriteScale   = 1.08f;
constexpr float kSpriteAdvance = 1.15f;
constexpr uint32_t kVS15       = 0xFE0E;
constexpr uint32_t kVS16       = 0xFE0F;

bool decodeOne(std::string_view text, size_t pos, uint32_t& cp, size_t& length)
{
    if (pos >= text.size())
        return false;
    const unsigned char* s = reinterpret_cast<const unsigned char*>(text.data() + pos);
    const size_t left = text.size() - pos;
    const unsigned char b0 = s[0];
    if (b0 < 0x80)
    {
        cp = b0;
        length = 1;
    }
    else if ((b0 & 0xE0) == 0xC0 && left >= 2)
    {
        cp = ((b0 & 0x1Fu) << 6) | (s[1] & 0x3Fu);
        length = 2;
    }
    else if ((b0 & 0xF0) == 0xE0 && left >= 3)
    {
        cp = ((b0 & 0x0Fu) << 12) | ((s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu);
        length = 3;
    }
    else if ((b0 & 0xF8) == 0xF0 && left >= 4)
    {
        cp = ((b0 & 0x07u) << 18) | ((s[1] & 0x3Fu) << 12) | ((s[2] & 0x3Fu) << 6) | (s[3] & 0x3Fu);
        length = 4;
    }
    else
    {
        cp = b0;
        length = 1;
    }
    return true;
}

bool isSpace(uint32_t cp)
{
    return cp == 0x20;
}

bool isNewline(uint32_t cp)
{
    return cp == 0x0A || cp == 0x0D || cp == 0x85;
}

// Same CJK ranges as NanoVG's nvgTextBreakLines.
bool isCjk(uint32_t cp)
{
    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3000 && cp <= 0x30FF) ||
           (cp >= 0xFF00 && cp <= 0xFFEF) || (cp >= 0x1100 && cp <= 0x11FF) ||
           (cp >= 0x3130 && cp <= 0x318F) || (cp >= 0xAC00 && cp <= 0xD7AF);
}

} // namespace

ColorEmojiText& ColorEmojiText::instance()
{
    static ColorEmojiText inst;
    return inst;
}

void ColorEmojiText::setAtlas(NVGcontext* vg, int image, int width, int height, int cellSize, int columns,
    const uint32_t* codepoints, size_t codepointCount,
    const uint32_t* textDefault, size_t textDefaultCount)
{
    vg_              = vg;
    image_           = image;
    width_           = width;
    height_          = height;
    cellSize_        = cellSize;
    columns_         = columns;
    codepoints_      = codepoints;
    codepointCount_  = codepointCount;
    textDefault_     = textDefault;
    textDefaultCount_ = textDefaultCount;
}

void ColorEmojiText::clearAtlas()
{
    vg_ = nullptr;
    image_ = -1;
}

void ColorEmojiText::setSequences(const uint32_t* codepoints, const uint8_t* lengths,
    const uint32_t* atlasIndices, size_t count)
{
    trie_.clear();
    sequenceCodepoints_.clear();
    maxSequenceLength_ = 1;
    if (!codepoints || !lengths || !atlasIndices || !count)
        return;
    size_t total = 0;
    for (size_t i = 0; i < count; i++)
    {
        total += lengths[i];
        maxSequenceLength_ = std::max(maxSequenceLength_, static_cast<int>(lengths[i]));
    }
    sequenceCodepoints_.assign(codepoints, codepoints + total);
    trie_.emplace_back();
    size_t offset = 0;
    for (size_t i = 0; i < count; i++)
    {
        const size_t length = lengths[i];
        int node = 0;
        for (size_t j = 0; j < length; j++)
        {
            const uint32_t cp = sequenceCodepoints_[offset + j];
            int next = -1;
            for (const auto& child : trie_[node].children)
            {
                if (child.first == cp)
                {
                    next = child.second;
                    break;
                }
            }
            if (next < 0)
            {
                next = static_cast<int>(trie_.size());
                trie_.emplace_back();
                trie_[node].children.emplace_back(cp, next);
            }
            node = next;
        }
        trie_[node].terminal = static_cast<int>(atlasIndices[i]);
        offset += length;
    }
    for (auto& node : trie_)
    {
        std::sort(node.children.begin(), node.children.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
    }
}

int ColorEmojiText::indexOf(uint32_t codepoint) const
{
    if (!codepoints_ || !codepointCount_)
        return -1;
    const uint32_t* end = codepoints_ + codepointCount_;
    const uint32_t* it  = std::lower_bound(codepoints_, end, codepoint);
    return (it != end && *it == codepoint) ? static_cast<int>(it - codepoints_) : -1;
}

bool ColorEmojiText::isTextDefault(uint32_t codepoint) const
{
    if (!textDefault_ || !textDefaultCount_)
        return false;
    return std::binary_search(textDefault_, textDefault_ + textDefaultCount_, codepoint);
}

ColorEmojiText::Unit ColorEmojiText::nextUnit(std::string_view text, size_t pos) const
{
    Unit unit;
    unit.begin = pos;
    unit.end   = pos;
    if (pos >= text.size())
        return unit;
    uint32_t cp = 0;
    size_t len = 0;
    decodeOne(text, pos, cp, len);
    unit.codepoint = cp;
    unit.end       = pos + len;

    // Composite emoji must be matched before single codepoints (skin tone,
    // flags, ZWJ sequences, keycaps). The trie keys ignore VS16/VS15, so all
    // commonly emitted qualified/minimally-qualified forms canonicalize here.
    if (ready() && !trie_.empty())
    {
        int node = 0;
        int bestIndex = -1;
        size_t bestEnd = pos;
        size_t scan = pos;
        int normalizedCount = 0;
        while (scan < text.size())
        {
            uint32_t seqCp = 0;
            size_t seqLen = 0;
            decodeOne(text, scan, seqCp, seqLen);
            if (seqCp == kVS15)
            {
                bestIndex = -1; // explicit text presentation: never color this sequence
                break;
            }
            if (seqCp == kVS16)
            {
                scan += seqLen;
                if (bestIndex >= 0)
                    bestEnd = scan; // consume trailing VS16 as part of the matched unit
                continue;
            }
            if (normalizedCount >= maxSequenceLength_)
                break;
            const auto& children = trie_[node].children;
            const auto it = std::lower_bound(children.begin(), children.end(), seqCp,
                [](const auto& child, uint32_t value) { return child.first < value; });
            if (it == children.end() || it->first != seqCp)
                break;
            node = it->second;
            scan += seqLen;
            normalizedCount++;
            if (trie_[node].terminal >= 0)
            {
                bestIndex = trie_[node].terminal;
                bestEnd = scan;
            }
        }
        if (bestIndex >= 0)
        {
            unit.end = bestEnd;
            unit.index = bestIndex;
            unit.color = true;
            return unit;
        }
    }

    uint32_t nextCp = 0;
    size_t nextLen = 0;
    const bool hasNext = decodeOne(text, unit.end, nextCp, nextLen) &&
                         (nextCp == kVS15 || nextCp == kVS16);
    const int rawIndex = indexOf(cp);
    if (rawIndex >= 0)
    {
        if (hasNext && nextCp == kVS16)
        {
            unit.end   = pos + len + nextLen;
            unit.index = rawIndex;
            unit.color = ready();
            return unit;
        }
        if (hasNext && nextCp == kVS15)
        {
            unit.end = pos + len + nextLen; // explicit text presentation
            return unit;
        }
        if (!isTextDefault(cp))
        {
            unit.index = rawIndex;
            unit.color = ready();
            return unit;
        }
        return unit;
    }
    if (hasNext)
        unit.end = pos + len + nextLen; // keep selectors attached to their base
    return unit;
}

bool ColorEmojiText::containsEmoji(std::string_view text) const
{
    if (!ready())
        return false;
    size_t pos = 0;
    while (pos < text.size())
    {
        const Unit unit = nextUnit(text, pos);
        if (unit.color)
            return true;
        if (unit.end <= pos)
            break;
        pos = unit.end;
    }
    return false;
}

ColorEmojiText::LineMetrics ColorEmojiText::measureLine(
    NVGcontext* vg, std::string_view text, float fontSize) const
{
    LineMetrics metrics;
    if (!vg || text.empty())
        return metrics;
    size_t pos = 0;
    while (pos < text.size())
    {
        const Unit first = nextUnit(text, pos);
        if (first.end <= pos)
            break;
        if (first.color)
        {
            metrics.width += fontSize * kSpriteAdvance;
            metrics.hasColor = true;
            pos = first.end;
            continue;
        }
        const size_t start = pos;
        pos = first.end;
        while (pos < text.size())
        {
            const Unit next = nextUnit(text, pos);
            if (next.color || next.end <= pos)
                break;
            pos = next.end;
        }
        metrics.width += nvgTextBounds(vg, 0.0f, 0.0f, text.data() + start, text.data() + pos, nullptr);
    }
    return metrics;
}

float ColorEmojiText::drawLine(NVGcontext* vg, std::string_view text, float leftX, float baselineY,
    float fontSize, NVGcolor color) const
{
    if (!vg || !ready() || text.empty())
        return 0.0f;
    nvgSave(vg);
    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
    float ascender = 0.0f;
    nvgTextMetrics(vg, &ascender, nullptr, nullptr);
    const float spriteSize = fontSize * kSpriteScale;
    const float spriteTop  = baselineY - ascender + (fontSize - spriteSize) * 0.5f;
    const float rows = static_cast<float>(height_ / cellSize_);
    float cursor = leftX;
    size_t pos = 0;
    while (pos < text.size())
    {
        const Unit first = nextUnit(text, pos);
        if (first.end <= pos)
            break;
        if (first.color)
        {
            const int index = first.index;
            const float size = spriteSize;
            const float ox = cursor - (index % columns_) * size;
            const float oy = spriteTop - (index / columns_) * size;
            const NVGpaint paint = nvgImagePattern(vg, ox, oy, columns_ * size, rows * size,
                0.0f, image_, color.a);
            nvgBeginPath(vg);
            nvgRect(vg, cursor, spriteTop, size, size);
            nvgFillPaint(vg, paint);
            nvgFill(vg);
            cursor += fontSize * kSpriteAdvance;
            pos = first.end;
            continue;
        }
        const size_t start = pos;
        pos = first.end;
        while (pos < text.size())
        {
            const Unit next = nextUnit(text, pos);
            if (next.color || next.end <= pos)
                break;
            pos = next.end;
        }
        nvgFontSize(vg, fontSize);
        nvgFillColor(vg, color);
        cursor = nvgText(vg, cursor, baselineY, text.data() + start, text.data() + pos);
    }
    nvgRestore(vg);
    return cursor - leftX;
}

std::vector<std::string> ColorEmojiText::wrapLines(
    NVGcontext* vg, std::string_view text, float fontSize, float maxWidth) const
{
    std::vector<std::string> lines;
    if (!vg || !ready() || text.empty())
        return lines;
    size_t lineStart = 0;
    size_t pos = 0;
    size_t lastBreak = std::string_view::npos;
    while (pos < text.size())
    {
        const Unit unit = nextUnit(text, pos);
        if (unit.end <= pos)
            break;
        if (isNewline(unit.codepoint))
        {
            lines.emplace_back(text.substr(lineStart, pos - lineStart));
            pos = unit.end;
            lineStart = pos;
            lastBreak = std::string_view::npos;
            continue;
        }
        const LineMetrics candidate = measureLine(vg, text.substr(lineStart, unit.end - lineStart), fontSize);
        if (candidate.width > maxWidth && unit.begin > lineStart)
        {
            size_t br = lastBreak;
            if (unit.color || isCjk(unit.codepoint))
                br = unit.begin;
            if (br == std::string_view::npos || br <= lineStart)
                br = unit.begin;
            if (br > lineStart)
            {
                lines.emplace_back(text.substr(lineStart, br - lineStart));
                lineStart = br;
                while (lineStart < text.size())
                {
                    const Unit leading = nextUnit(text, lineStart);
                    if (leading.end <= lineStart || !isSpace(leading.codepoint))
                        break;
                    lineStart = leading.end;
                }
                pos = lineStart;
                lastBreak = std::string_view::npos;
                continue;
            }
        }
        pos = unit.end;
        if (isSpace(unit.codepoint) || isCjk(unit.codepoint) || unit.color)
            lastBreak = pos;
        if (pos >= text.size())
        {
            lines.emplace_back(text.substr(lineStart, pos - lineStart));
            lineStart = pos;
        }
    }
    if (lineStart < text.size())
        lines.emplace_back(text.substr(lineStart));
    return lines;
}

} // namespace brls
