#pragma once

namespace kazumi {

// Shared episode-panel layout choice: 4-column grid by default, single column
// in list mode. Kept pure so host tests can lock the behavior.
constexpr int episodeGridColumns(bool listView) {
    return listView ? 1 : 6;
}

constexpr int posterGridColumns(int windowWidth) {
    // Poster geometry remains 174px + 12px gap: five fit a 1280p handheld row.
    return windowWidth >= 2400 ? 6 : (windowWidth >= 1000 ? 5 : 3);
}

constexpr int settingsSectionCount() {
    return 4;
}

inline const char* settingsSectionTitle(int index) {
    static const char* titles[] = {"外观", "网络类型", "播放与弹幕", "应用"};
    return index >= 0 && index < settingsSectionCount() ? titles[index] : "";
}

}  // namespace kazumi
