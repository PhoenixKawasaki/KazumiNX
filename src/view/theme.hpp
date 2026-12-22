#pragma once
#include <borealis.hpp>
#include <cstdio>
#include <string>

#include "core/ui_theme_tokens.hpp"

namespace kazumi {
inline bool darkTheme() {
    return brls::Application::getThemeVariant() == brls::ThemeVariant::DARK;
}
inline bool& oledMode() {
    static bool value = false;
    return value;
}
inline bool oledActive() {
    return darkTheme() && oledMode();
}
inline NVGcolor rgbToken(int rgb) {
    return nvgRGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}
inline NVGcolor themeColor(const std::string& token) {
    return brls::Application::getTheme()[token];
}
// Base page background: exactly the Switch/Borealis theme value
// (#EBEBEB light / #2D2D2D dark).
inline NVGcolor pageBackgroundColor() {
    if (oledActive()) return rgbToken(theme_tokens::kOledBackground);
    return themeColor("brls/background");
}
// Tonal surfaces derived from the Switch neutral base. Light is a near-white
// sheet over #EBEBEB; dark lifts the card slightly above #2D2D2D.
inline NVGcolor surfaceColor() {
    if (oledActive()) return rgbToken(theme_tokens::kOledSurface);
    return darkTheme() ? nvgRGB(58, 58, 58) : nvgRGB(248, 248, 248);
}
inline NVGcolor surfaceRaisedColor() {
    if (oledActive()) return rgbToken(theme_tokens::kOledSurfaceRaised);
    return darkTheme() ? nvgRGB(68, 68, 68) : nvgRGB(255, 255, 255);
}
inline NVGcolor surfaceMutedColor() {
    if (oledActive()) return rgbToken(theme_tokens::kOledSurfaceMuted);
    return darkTheme() ? nvgRGB(50, 50, 50) : nvgRGB(224, 224, 224);
}
inline NVGcolor outlineColor() {
    if (oledActive()) return rgbToken(theme_tokens::kOledOutline);
    return darkTheme() ? nvgRGB(88, 88, 88) : nvgRGB(204, 204, 204);
}
// Accent comes straight from Borealis's Switch theme tokens
// (light: #314FEB, dark: #00FFCC).
inline NVGcolor accentColor() {
    return themeColor("brls/accent");
}
inline NVGcolor onAccentColor() {
    return themeColor("brls/button/primary_enabled_text");
}
inline NVGcolor blendColors(NVGcolor base, NVGcolor overlay, float amount) {
    const float weight = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
    return nvgRGBAf(base.r + (overlay.r - base.r) * weight,
                    base.g + (overlay.g - base.g) * weight,
                    base.b + (overlay.b - base.b) * weight,
                    base.a + (overlay.a - base.a) * weight);
}
// Material 3 tonal "container" roles, seeded by the Nintendo Switch accent
// and mixed into the current Switch/OLED neutral surface. Chips and other
// selected controls use this soft filled treatment instead of a saturated
// accent slab; focus rings and primary action buttons keep the true accent.
inline NVGcolor tonalContainerColor(float accentWeight = 0.16f) {
    return blendColors(surfaceRaisedColor(), accentColor(), accentWeight);
}
inline NVGcolor onTonalContainerColor() {
    return accentColor();
}
inline NVGcolor dividerColor() {
    return themeColor("brls/sidebar/separator");
}
inline NVGcolor primaryTextColor() {
    return themeColor("brls/text");
}
inline NVGcolor secondaryTextColor() {
    return themeColor("brls/header/subtitle");
}
inline NVGcolor errorColor() {
    return darkTheme() ? nvgRGB(255, 138, 128) : nvgRGB(183, 28, 28);
}
inline brls::ThemeVariant& systemTheme() {
    static auto value = brls::ThemeVariant::LIGHT;
    return value;
}
inline int& themeMode() {
    static int value = 2; // 0 light, 1 dark, 2 system
    return value;
}
inline void syncBorealisThemeTokens() {
    auto& light = brls::Theme::getLightTheme();
    auto& dark = brls::Theme::getDarkTheme();

    // True OLED dark surfaces applied directly to Borealis theme tokens so
    // AppletFrame, TabFrame, Sidebar, Dialog, and ScrollingFrame all honor OLED.
    if (oledMode()) {
        dark.addColor("brls/clear", rgbToken(theme_tokens::kOledBackground));
        dark.addColor("brls/background", rgbToken(theme_tokens::kOledBackground));
        dark.addColor("brls/sidebar/background", nvgRGB(10, 10, 10));
        dark.addColor("brls/sidebar/separator", nvgRGB(38, 38, 38));
        dark.addColor("brls/highlight/background", nvgRGB(14, 14, 14));
    } else {
        dark.addColor("brls/clear", nvgRGB(45, 45, 45));
        dark.addColor("brls/background", nvgRGB(45, 45, 45));
        dark.addColor("brls/sidebar/background", nvgRGB(50, 50, 50));
        dark.addColor("brls/sidebar/separator", nvgRGB(81, 81, 81));
        dark.addColor("brls/highlight/background", nvgRGB(31, 34, 39));
    }

    // Accent and focus colours are owned entirely by Borealis's built-in
    // Switch light/dark themes. Kazumi-style tonal surfaces are derived from
    // these tokens on demand; never mutate the focus gradient or sidebar hue.
}
inline int nextThemeMode(int current) {
    // From "follow system" (2), first press switches immediately to the opposite
    // appearance so the user always sees instant visual feedback on click 1.
    if (systemTheme() == brls::ThemeVariant::LIGHT) {
        return current == 2 ? 1 : (current == 1 ? 0 : 2);
    }
    return current == 2 ? 0 : (current == 0 ? 1 : 2);
}
inline void applyThemeMode() {
    syncBorealisThemeTokens();
    auto variant = themeMode() == 2 ? systemTheme() :
        themeMode() == 1 ? brls::ThemeVariant::DARK : brls::ThemeVariant::LIGHT;
    brls::Application::getPlatform()->setThemeVariant(variant);
}
inline void loadThemePreference() {
    systemTheme() = brls::Application::getPlatform()->getThemeVariant();
#ifdef __SWITCH__
    FILE* file = std::fopen("sdmc:/switch/KazumiNX/theme.txt", "rb");
    if (file) {
        int value = std::fgetc(file);
        std::fclose(file);
        if (value >= '0' && value <= '2') {
            themeMode() = value - '0';
        }
    }
#endif
#ifdef __SWITCH__
    if (FILE* oled = std::fopen("sdmc:/switch/KazumiNX/oled.txt", "rb")) {
        const int value = std::fgetc(oled);
        std::fclose(oled);
        oledMode() = value == '1';
    }
    // Retired in the Kazumi UI refactor: custom accent presets used to live
    // here. Remove the stale file so imported/updated installs return to the
    // Nintendo Switch default accent on their very next launch.
    std::remove("sdmc:/switch/KazumiNX/accent.txt");
#endif
    applyThemeMode();
}
inline void saveThemePreference() {
#ifdef __SWITCH__
    FILE* file = std::fopen("sdmc:/switch/KazumiNX/theme.txt", "wb");
    if (!file) return;
    std::fputc('0' + themeMode(), file);
    std::fclose(file);
#endif
}
inline void saveOledPreference() {
#ifdef __SWITCH__
    FILE* file = std::fopen("sdmc:/switch/KazumiNX/oled.txt", "wb");
    if (!file) return;
    std::fputc(oledMode() ? '1' : '0', file);
    std::fclose(file);
#endif
}
} // namespace kazumi
