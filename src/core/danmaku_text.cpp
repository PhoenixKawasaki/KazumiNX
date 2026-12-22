#include "core/danmaku_text.hpp"

#include <atomic>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/emoji_glyph_coverage.hpp"
#include "core/color_emoji_table.hpp"
#include "core/color_emoji_presentation.hpp"
#include "core/color_emoji_sequences.hpp"

namespace kazumi {
namespace {

std::atomic<bool> gEmojiFontAvailable{false};
std::atomic<bool> gColorEmojiAvailable{false};

struct SequenceTrieNode {
    std::vector<std::pair<uint32_t, int>> children;
    int terminal = -1;
};

const std::vector<SequenceTrieNode>& sequenceTrie() {
    static const std::vector<SequenceTrieNode> trie = [] {
        std::vector<SequenceTrieNode> nodes(1);
        size_t offset = 0;
        for (size_t i = 0; i < color_emoji::kSequenceCount; ++i) {
            const size_t length = color_emoji::kSequenceLengths[i];
            int node = 0;
            for (size_t j = 0; j < length; ++j) {
                const uint32_t cp = color_emoji::kSequenceCodepoints[offset + j];
                int next = -1;
                for (const auto& child : nodes[node].children) {
                    if (child.first == cp) {
                        next = child.second;
                        break;
                    }
                }
                if (next < 0) {
                    next = static_cast<int>(nodes.size());
                    nodes.emplace_back();
                    nodes[node].children.emplace_back(cp, next);
                }
                node = next;
            }
            nodes[node].terminal = static_cast<int>(color_emoji::kSequenceAtlasIndex[i]);
            offset += length;
        }
        for (auto& node : nodes) {
            std::sort(node.children.begin(), node.children.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });
        }
        return nodes;
    }();
    return trie;
}

size_t decodeForMatch(const std::string& text, size_t pos, uint32_t& cp) {
    if (pos >= text.size()) return 0;
    const unsigned char b0 = static_cast<unsigned char>(text[pos]);
    size_t len = 0;
    if (b0 < 0x80) { cp = b0; len = 1; }
    else if ((b0 & 0xE0) == 0xC0) { cp = b0 & 0x1F; len = 2; }
    else if ((b0 & 0xF0) == 0xE0) { cp = b0 & 0x0F; len = 3; }
    else if ((b0 & 0xF8) == 0xF0) { cp = b0 & 0x07; len = 4; }
    else return 0;
    if (pos + len > text.size()) return 0;
    for (size_t k = 1; k < len; ++k) {
        const unsigned char bk = static_cast<unsigned char>(text[pos + k]);
        if ((bk & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (bk & 0x3F);
    }
    return len;
}

bool isTextDefaultAtlasGlyph(uint32_t cp) {
    return std::binary_search(std::begin(color_emoji::kTextDefaultCodepoints),
                              std::end(color_emoji::kTextDefaultCodepoints), cp);
}

// Longest-prefix match against the same GSUB-derived normalized sequence keys
// used by ColorEmojiText. Returns the number of original bytes to preserve,
// including optional VS16 selectors inside/after the sequence.
bool matchColorEmojiSequence(const std::string& text, size_t pos, size_t& consumed) {
    if (!gColorEmojiAvailable.load()) return false;
    const auto& trie = sequenceTrie();
    int node = 0;
    int best = -1;
    size_t scan = pos;
    size_t bestEnd = pos;
    int normalized = 0;
    while (scan < text.size()) {
        uint32_t cp = 0;
        const size_t len = decodeForMatch(text, scan, cp);
        if (!len) break;
        if (cp == 0xFE0E) { best = -1; break; }
        if (cp == 0xFE0F) {
            scan += len;
            if (best >= 0) bestEnd = scan;
            continue;
        }
        if (normalized >= color_emoji::kMaxSequenceLength) break;
        const auto& children = trie[node].children;
        const auto it = std::lower_bound(children.begin(), children.end(), cp,
                                         [](const auto& child, uint32_t value) {
                                             return child.first < value;
                                         });
        if (it == children.end() || it->first != cp) break;
        node = it->second;
        scan += len;
        ++normalized;
        if (trie[node].terminal >= 0) {
            best = trie[node].terminal;
            bestEnd = scan;
        }
    }
    if (best < 0) return false;
    consumed = bestEnd - pos;
    return consumed > 0;
}

bool alwaysDrop(uint32_t cp) {
    if (cp < 0x20 || cp == 0x7F) return true;          // C0 controls / DEL
    if (cp == 0xFEFF) return true;                      // BOM / zero-width no-break space
    if (cp >= 0xFE00 && cp <= 0xFE0F) return true;      // variation selectors
    if (cp == 0x20E3) return true;                      // combining keycap (no shaping)
    if (cp >= 0x200B && cp <= 0x200F) return true;      // zero-width spaces / joiner / bidi marks
    if (cp >= 0x202A && cp <= 0x202E) return true;      // bidi embedding controls
    if (cp >= 0x2060 && cp <= 0x206F) return true;      // word joiner / invisible operators
    if (cp >= 0xE000 && cp <= 0xF8FF) return true;      // private use
    if (cp >= 0xE0000 && cp <= 0xE007F) return true;    // emoji tag sequences
    return false;
}

bool knownBaseFontSymbol(uint32_t cp) {
    switch (cp) {
        case 0x00B1:  // ±
        case 0x00D7:  // ×
        case 0x2016:  // ‖
        case 0x2190:  // ←
        case 0x2191:  // ↑
        case 0x2192:  // →
        case 0x2193:  // ↓
        case 0x25A0:  // ■
        case 0x25B6:  // ▶
            return true;
        default:
            return false;
    }
}

bool dropCodepoint(uint32_t cp) {
    if (alwaysDrop(cp)) return true;
    if (knownBaseFontSymbol(cp)) return false;
    const bool haveEmojiFont = gEmojiFontAvailable.load();
    const bool haveColorAtlas = gColorEmojiAvailable.load();
    const bool inEmojiFont = emoji_coverage::covers(cp);
    const bool inColorAtlas = color_emoji::covers(cp);
    const bool covered = (haveEmojiFont && inEmojiFont) || (haveColorAtlas && inColorAtlas);
    if (cp > 0xFFFF) {
        // Noto Emoji covers regular emoji/skin tones; rare CJK Ext B+ and very
        // new code points are not sent to the rendered string without coverage.
        return !covered;
    }
    // Arrows and misc symbols are partly unsupported by the Switch CJK fonts
    // (▸/↺ rendered as box-X). Preserve only glyphs confirmed in the base font
    // or covered by the bundled Noto Emoji fallback (❤ ✊ ✌ ⚠ …).
    if ((cp >= 0x2190 && cp <= 0x21FF) || (cp >= 0x2300 && cp <= 0x27BF) ||
        (cp >= 0x2B00 && cp <= 0x2BFF)) {
        return !covered;
    }
    return false;
}

}  // namespace

void setDanmakuEmojiFontAvailable(bool available) {
    gEmojiFontAvailable.store(available);
}

void setDanmakuColorEmojiAvailable(bool available) {
    gColorEmojiAvailable.store(available);
}

std::string sanitizeDanmakuText(const std::string& utf8) {
    std::string out;
    out.reserve(utf8.size());
    size_t i = 0;
    while (i < utf8.size()) {
        size_t sequenceLength = 0;
        if (matchColorEmojiSequence(utf8, i, sequenceLength)) {
            out.append(utf8, i, sequenceLength);
            i += sequenceLength;
            continue;
        }
        const unsigned char b0 = static_cast<unsigned char>(utf8[i]);
        if (b0 < 0x80) {
            if (!dropCodepoint(b0)) out.push_back(static_cast<char>(b0));
            ++i;
            continue;
        }
        int need = 0;
        uint32_t cp = 0;
        if ((b0 & 0xE0) == 0xC0) {
            need = 2;
            cp = b0 & 0x1F;
        } else if ((b0 & 0xF0) == 0xE0) {
            need = 3;
            cp = b0 & 0x0F;
        } else if ((b0 & 0xF8) == 0xF0) {
            need = 4;
            cp = b0 & 0x07;
        } else {
            ++i;  // invalid lead/continuation byte: drop, never emit U+FFFD
            continue;
        }
        if (i + static_cast<size_t>(need) > utf8.size()) break;
        bool valid = true;
        for (int k = 1; k < need; ++k) {
            const unsigned char bk = static_cast<unsigned char>(utf8[i + static_cast<size_t>(k)]);
            if ((bk & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (bk & 0x3F);
        }
        if (!valid) {
            ++i;
            continue;
        }
        if (gColorEmojiAvailable.load() && color_emoji::indexOf(cp) >= 0) {
            // Presentation-aware single-color units. Preserve VS16 (color) and
            // VS15 (text); default-text symbols without VS remain ordinary text.
            uint32_t nextCp = 0;
            const size_t nextLen = decodeForMatch(utf8, i + static_cast<size_t>(need), nextCp);
            if (nextLen && (nextCp == 0xFE0F || nextCp == 0xFE0E)) {
                out.append(utf8, i, static_cast<size_t>(need) + nextLen);
                i += static_cast<size_t>(need) + nextLen;
                continue;
            }
            if (!isTextDefaultAtlasGlyph(cp)) {
                out.append(utf8, i, static_cast<size_t>(need));
                i += static_cast<size_t>(need);
                continue;
            }
            // Text-default and no selector: ordinary font path, keep as-is.
            out.append(utf8, i, static_cast<size_t>(need));
            i += static_cast<size_t>(need);
            continue;
        }
        if (!dropCodepoint(cp)) out.append(utf8, i, static_cast<size_t>(need));
        i += static_cast<size_t>(need);
    }
    // Trim only whitespace at the edges left behind after dropping emoji.
    size_t begin = 0;
    while (begin < out.size() && std::isspace(static_cast<unsigned char>(out[begin]))) ++begin;
    size_t end = out.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(out[end - 1]))) --end;
    return out.substr(begin, end - begin);
}

}  // namespace kazumi
