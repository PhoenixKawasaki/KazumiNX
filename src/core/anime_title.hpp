#pragma once

#include <string>

#include "core/bangumi.hpp"
#include "core/http.hpp"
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

// Extract the first English/Latin alias from Animeko's /v2/subjects/<id>
// metadata. Used to give cover cards the same English title as the detail.
std::string parseAnimekoEnglishAlias(const std::string& jsonText);
std::string fetchAnimekoEnglishTitle(IHttpClient& http, int subjectId,
                                     std::string* error = nullptr);

// Translate a Bangumi subject tag for the current interface language. Common
// genre/category tags are mapped to English; Trad Chinese converts all text;
// proper names/studio names that have no localized form are preserved.
std::string localizeAnimeTag(const std::string& tag);

// Relation labels such as 续集/衍生/联动 follow the same UI language. English
// never displays a Chinese relation label: an untranslated one becomes the
// generic "Related".
std::string localizeAnimeRelation(const std::string& relation);

}  // namespace kazumi
