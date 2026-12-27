#include "core/i18n.hpp"

#include <atomic>
#include <cstdint>
#include <unordered_map>

#include "core/chinese_conversion.hpp"
#include "core/i18n_table.hpp"
#include "core/s2t_table.hpp"

namespace kazumi {
namespace {

std::atomic<int> gLanguage{static_cast<int>(UiLanguage::ZhHans)};

std::string valueOf(const char* value) { return value ? std::string(value) : std::string(); }

const std::unordered_map<std::string_view, const i18n_data::Entry*>& translations() {
    static const auto table = [] {
        std::unordered_map<std::string_view, const i18n_data::Entry*> out;
        for (const auto& entry : i18n_data::kEntries) out.emplace(entry.hans, &entry);
        return out;
    }();
    return table;
}

const std::unordered_map<std::string, std::string>& s2tMap() {
    static const auto map = [] {
        std::unordered_map<std::string, std::string> out;
        std::string raw(s2t_data::kTable);
        size_t pos = 0;
        while (pos < raw.size()) {
            const size_t end = raw.find('\n', pos);
            if (end == std::string::npos) break;
            size_t lineEnd = end;
            if (lineEnd > pos && raw[lineEnd - 1] == '\r') --lineEnd;
            const size_t tab = raw.find('\t', pos);
            if (tab != std::string::npos && tab < lineEnd) {
                out.emplace(raw.substr(pos, tab - pos), raw.substr(tab + 1, lineEnd - tab - 1));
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

bool looksLikeEnglishTitle(std::string_view text) {
    bool hasAsciiLetter = false;
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        if (lead < 0x80) {
            if ((lead >= 'A' && lead <= 'Z') || (lead >= 'a' && lead <= 'z')) {
                hasAsciiLetter = true;
            }
            ++i;
            continue;
        }
        size_t len = utf8CharLen(lead);
        if (i + len > text.size()) return false;
        uint32_t cp = 0;
        if (len == 2) {
            cp = ((lead & 0x1F) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F);
        } else if (len == 3) {
            cp = ((lead & 0x0F) << 12) |
                 ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(text[i + 2]) & 0x3F);
        } else if (len == 4) {
            cp = ((lead & 0x07) << 18) |
                 ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(text[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(text[i + 3]) & 0x3F);
        }
        // CJK ideographs, kana, Hangul, CJK punctuation and full-width forms
        // disqualify a title from being used as the English alias.
        if ((cp >= 0x2E80 && cp <= 0x30FF) || (cp >= 0x3400 && cp <= 0x9FFF) ||
            (cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0xF900 && cp <= 0xFAFF) ||
            (cp >= 0xFF00 && cp <= 0xFFEF)) {
            return false;
        }
        i += len;
    }
    return hasAsciiLetter;
}

}  // namespace

UiLanguage uiLanguage() { return static_cast<UiLanguage>(gLanguage.load()); }

void setUiLanguage(UiLanguage language) { gLanguage.store(static_cast<int>(language)); }

UiLanguage nextUiLanguage(UiLanguage language) {
    return static_cast<UiLanguage>((static_cast<int>(language) + 1) % 3);
}

const char* uiLanguageCode(UiLanguage language) {
    switch (language) {
        case UiLanguage::ZhHant: return "zh-Hant";
        case UiLanguage::English: return "en";
        default: return "zh-Hans";
    }
}

const char* uiLanguageName(UiLanguage language) {
    switch (language) {
        case UiLanguage::ZhHant: return "繁體中文";
        case UiLanguage::English: return "English";
        default: return "简体中文";
    }
}

const char* uiLanguageBorealisLocale(UiLanguage language) {
    switch (language) {
        case UiLanguage::ZhHant: return "zh-Hant";
        case UiLanguage::English: return "en-US";
        default: return "zh-Hans";
    }
}

UiLanguage uiLanguageFromCode(std::string_view code) {
    if (code == "en" || code == "en-US" || code == "en-GB") return UiLanguage::English;
    if (code == "zh-Hant" || code == "zh-TW" || code == "zh-HK" ||
        code == "zh-Hant-TW" || code == "zh-Hant-HK") {
        return UiLanguage::ZhHant;
    }
    return UiLanguage::ZhHans;
}

const char* titleLanguageCode(TitleLanguage language) {
    switch (language) {
        case TitleLanguage::ZhHant: return "zh-Hant";
        case TitleLanguage::English: return "en";
        default: return "zh-Hans";
    }
}

TitleLanguage titleLanguageFromCode(std::string_view code) {
    if (code == "en" || code == "en-US" || code == "en-GB") return TitleLanguage::English;
    if (code == "zh-Hant" || code == "zh-TW" || code == "zh-HK") return TitleLanguage::ZhHant;
    return TitleLanguage::ZhHans;
}

std::string animeTitleForLanguage(const std::string& preferred,
                                  const std::string& originalName,
                                  const std::string& englishTitle,
                                  TitleLanguage language) {
    switch (language) {
        case TitleLanguage::ZhHant: return toTraditionalChinese(preferred);
        case TitleLanguage::English:
            if (!englishTitle.empty()) return englishTitle;
            if (looksLikeEnglishTitle(originalName)) return originalName;
            if (looksLikeEnglishTitle(preferred)) return preferred;
            return preferred;
        default: return toSimplifiedChinese(preferred);
    }
}

std::string toTraditionalChinese(const std::string& text) {
    const auto& map = s2tMap();
    std::string out;
    out.reserve(text.size() + text.size() / 4);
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
        const auto it = map.find(key);
        out += it == map.end() ? key : it->second;
        i += len;
    }
    return out;
}

std::string uiText(std::string_view zhHans) {
    if (uiLanguage() == UiLanguage::ZhHans) return std::string(zhHans);
    const auto& table = translations();
    const auto it = table.find(zhHans);
    if (uiLanguage() == UiLanguage::ZhHant) {
        if (it != table.end()) return valueOf(it->second->hant);
        return toTraditionalChinese(std::string(zhHans));
    }
    if (it != table.end()) return valueOf(it->second->en);
    return std::string(zhHans);
}

std::string uiFormat(std::string_view zhHansTemplate,
                     std::initializer_list<std::string> arguments) {
    std::string text = uiText(zhHansTemplate);
    size_t index = 0;
    for (const auto& argument : arguments) {
        const std::string marker = "{" + std::to_string(index++) + "}";
        size_t pos = 0;
        while ((pos = text.find(marker, pos)) != std::string::npos) {
            text.replace(pos, marker.size(), argument);
            pos += argument.size();
        }
    }
    return text;
}

}  // namespace kazumi
