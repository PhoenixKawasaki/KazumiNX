#pragma once

#include <string>

#include "core/bangumi.hpp"
#include "core/i18n.hpp"

namespace kazumi {

// Anime title displayed in the app UI. It is anchored to the interface
// language (no separate title-language setting): simplified/traditional UI
// converts the Bangumi display name, English UI prefers available English
// metadata and otherwise falls back to the original title.
inline std::string displayAnimeTitle(const BangumiItem& item,
                                     const std::string& englishTitle = {}) {
    return animeTitleForLanguage(item.displayName(), item.name, englishTitle,
                                 titleLanguageForUi(uiLanguage()));
}

}  // namespace kazumi
