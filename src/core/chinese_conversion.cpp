#include "core/chinese_conversion.hpp"

#include <unordered_map>

#include "core/t2s_table.hpp"

namespace kazumi {
namespace {

const std::unordered_map<std::string, std::string>& t2sMap() {
    static const std::unordered_map<std::string, std::string> map = [] {
        std::unordered_map<std::string, std::string> out;
        std::string raw(t2s_data::kTable);
        size_t pos = 0;
        while (pos < raw.size()) {
            size_t end = raw.find('\n', pos);
            if (end == std::string::npos) end = raw.size();
            if (end > pos && raw[end - 1] == '\r') --end;
            const size_t tab = raw.find('\t', pos);
            if (tab != std::string::npos && tab < end) {
                out.emplace(raw.substr(pos, tab - pos), raw.substr(tab + 1, end - tab - 1));
            }
            pos = end + 1;
        }
        return out;
    }();
    return map;
}

size_t utf8CharLen(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

}  // namespace

std::string toSimplifiedChinese(const std::string& text) {
    const auto& map = t2sMap();
    std::string out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        if (lead < 0x80) {
            out.push_back(text[i]);
            ++i;
            continue;
        }
        size_t len = utf8CharLen(lead);
        if (i + len > text.size()) len = text.size() - i;
        const std::string key = text.substr(i, len);
        auto it = map.find(key);
        if (it != map.end()) {
            out += it->second;
        } else {
            out.append(text, i, len);
        }
        i += len;
    }
    return out;
}

}  // namespace kazumi
