#pragma once

#include <string>
#include <vector>

namespace kazumi {

// Borealis writes colored log lines with ESC[...m sequences. They are useful
// in a terminal but show up as garbage in the SD log viewer/export. Strip CSI
// sequences (and lone ESC controls) before presenting log text.
inline std::string stripAnsiEscapes(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c != 0x1B) {
            out.push_back(text[i]);
            continue;
        }
        if (i + 1 < text.size() && text[i + 1] == '[') {
            i += 2;
            // CSI parameters/intermediates are 0x20..0x3F; final is 0x40..0x7E.
            while (i < text.size()) {
                const unsigned char ch = static_cast<unsigned char>(text[i]);
                if (ch >= 0x40 && ch <= 0x7E) break;
                ++i;
            }
        } else if (i + 1 < text.size()) {
            ++i;
        }
    }
    return out;
}

constexpr size_t logLineLimitForIndex(int index) {
    const size_t limits[] = {120, 240, 60};
    return limits[index % 3];
}

inline size_t logLineCount(const std::string& text) {
    if (text.empty()) return 0;
    size_t lines = 1;
    for (char c : text) {
        if (c == '\n') ++lines;
    }
    return lines;
}

// Returns at most maxLines complete lines from the end of text. A single
// trailing newline is ignored, and the returned text has no trailing newline.
inline std::string tailLines(const std::string& text, size_t maxLines) {
    if (maxLines == 0 || text.empty()) return {};
    size_t end = text.size();
    if (text[end - 1] == '\n') --end;
    if (end == 0) return {};
    size_t lines = 1;
    for (size_t i = end; i > 0;) {
        --i;
        if (text[i] == '\n') {
            if (lines == maxLines) return text.substr(i + 1, end - i - 1);
            ++lines;
        }
    }
    return text.substr(0, end);
}

// level: 0 = all, 1 = warnings + errors, 2 = errors only.
inline std::string filterLogLines(const std::string& text, int level) {
    if (level <= 0) return text;
    std::string out;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(start, end - start);
        const bool warning = line.find("[WARNING]") != std::string::npos;
        const bool error = line.find("[ERROR]") != std::string::npos;
        const bool keep = level == 1 ? (warning || error) : error;
        if (keep) {
            if (!out.empty()) out.push_back('\n');
            out += line;
        }
        if (end == text.size()) break;
        start = end + 1;
    }
    return out;
}

}  // namespace kazumi
