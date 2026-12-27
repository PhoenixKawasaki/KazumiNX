#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

namespace kazumi {

enum class UiLanguage { ZhHans = 0, ZhHant = 1, English = 2 };
enum class TitleLanguage { ZhHans = 0, ZhHant = 1, English = 2 };

UiLanguage uiLanguage();
void setUiLanguage(UiLanguage language);
UiLanguage nextUiLanguage(UiLanguage language);
const char* uiLanguageCode(UiLanguage language);
const char* uiLanguageName(UiLanguage language);
// Locale directory name used by Borealis's built-in hints/dialogs.
const char* uiLanguageBorealisLocale(UiLanguage language);
UiLanguage uiLanguageFromCode(std::string_view code);

const char* titleLanguageCode(TitleLanguage language);
TitleLanguage titleLanguageFromCode(std::string_view code);
// Detail-page anime title localization. Simplified/Traditional convert the
// preferred display title; English prefers known English metadata and falls
// back to the original/display title when none is available.
std::string animeTitleForLanguage(const std::string& preferred,
                                  const std::string& originalName,
                                  const std::string& englishTitle,
                                  TitleLanguage language);

// Exact built-in UI text translation. Dynamic strings use uiFormat() with a
// template key containing {0}, {1}, ... for runtime values.
std::string uiText(std::string_view zhHans);
std::string uiFormat(std::string_view zhHansTemplate,
                     std::initializer_list<std::string> arguments);
std::string toTraditionalChinese(const std::string& text);

}  // namespace kazumi
