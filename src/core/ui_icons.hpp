#pragma once

#include <string>

namespace kazumi {
namespace icons {

// Codepoints from Material Icons (the font bundled at
// romfs:/material/MaterialIcons-Regular.ttf).
constexpr unsigned kChevronRight = 0xE5CC;
constexpr unsigned kSettings = 0xE8B8;
constexpr unsigned kHome = 0xE88A;
constexpr unsigned kTimeline = 0xE922;
constexpr unsigned kSearch = 0xE8B6;
constexpr unsigned kFavorite = 0xE87D;
constexpr unsigned kFavoriteBorder = 0xE87E;
constexpr unsigned kPalette = 0xE40A;
constexpr unsigned kStar = 0xE838;
constexpr unsigned kStarBorder = 0xE83A;
constexpr unsigned kClose = 0xE5CD;
constexpr unsigned kRefresh = 0xE5D5;
constexpr unsigned kExpandMore = 0xE5CF;
constexpr unsigned kDelete = 0xE872;

inline std::string utf8(unsigned cp) {
    std::string out;
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return out;
}

}  // namespace icons
}  // namespace kazumi
