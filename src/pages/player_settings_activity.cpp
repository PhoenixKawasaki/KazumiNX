#include "pages/player_settings_activity.hpp"

#include <cstdio>
#include <functional>

#include "core/player_math.hpp"
#include "core/store.hpp"
#include "core/ui_typography.hpp"
#include "core/ui_material.hpp"
#include "view/theme.hpp"
#include "view/touch.hpp"
#include "view/icon_label.hpp"
#include "view/ui_dialogs.hpp"
#include "view/localized_label.hpp"

namespace kazumi {
namespace {

brls::View* makeSettingRow(const std::string& title, const std::string& subtitle,
                           std::function<void()> onClick, brls::Label** outTitle = nullptr) {
    auto* row = new brls::Box();
    row->setAxis(brls::Axis::ROW);
    row->setAlignItems(brls::AlignItems::CENTER);
    row->setPadding(material::rowPaddingV, material::rowPaddingH,
                    material::rowPaddingV, material::rowPaddingH);
    row->setMarginBottom(material::rowMarginBottom);
    row->setCornerRadius(material::switchCardRadius);
    row->setHighlightCornerRadius(material::switchCardRadius);
    row->setBackgroundColor(surfaceRaisedColor());
    row->setBorderColor(outlineColor());
    row->setBorderThickness(1.0f);
    row->setFocusable(true);
    row->setHideHighlightBackground(true);

    auto* textCol = new brls::Box();
    textCol->setAxis(brls::Axis::COLUMN);
    textCol->setGrow(1.0f);
    auto* titleLabel = new LocalizedLabel();
    titleLabel->setFontSize(material::rowTitleFontSize);
    titleLabel->setTextColor(primaryTextColor());
    titleLabel->setText(title);
    textCol->addView(titleLabel);
    if (outTitle) *outTitle = titleLabel;

    if (!subtitle.empty()) {
        auto* subtitleLabel = new LocalizedLabel();
        subtitleLabel->setFontSize(material::rowSubtitleFontSize);
        subtitleLabel->setMarginTop(material::rowSubtitleGap);
        subtitleLabel->setTextColor(secondaryTextColor());
        subtitleLabel->setText(subtitle);
        textCol->addView(subtitleLabel);
    }
    row->addView(textCol);

    row->registerClickAction([cb = std::move(onClick)](brls::View*) {
        cb();
        return true;
    });
    enableTouchTap(row);
    return row;
}

}  // namespace

void PlayerSettingsActivity::refreshSummary() {
    const auto prefs = LocalStore::instance().playerPreferences();
    if (summaryLabel_) {
        static const char* kSourceNames[] = {"自动合并全部", "优先弹弹play", "优先中转源"};
        auto number = [](double value, const char* format) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), format, value);
            return std::string(buf);
        };
        summaryLabel_->setText(uiFormat(
            "当前：静音 {0} · 弹幕 {1}%/{2}x/{3}% · 区域 {4}% · 弹幕源 {5} · 片尾 {6}s",
            {uiText(prefs.muted ? "开" : "关"),
             number(prefs.danmakuOpacity * 100.0, "%.0f"),
             number(prefs.danmakuSpeed, "%.1f"), number(prefs.danmakuFontScale * 100.0, "%.0f"),
             number(prefs.danmakuArea * 100.0, "%.0f"),
             uiText(kSourceNames[prefs.danmakuSourceMode % 3]),
             number(prefs.skipOutroSec, "%.0f")}));
    }
    if (muteLabel_) muteLabel_->setText(prefs.muted ? "静音：开" : "静音：关");
    if (opacityLabel_) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.0f", prefs.danmakuOpacity * 100.0);
        opacityLabel_->setText(uiFormat("弹幕透明度：{0}%", {buf}));
    }
    if (speedLabel_) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1f", prefs.danmakuSpeed);
        speedLabel_->setText(uiFormat("弹幕速度：{0}x", {buf}));
    }
    if (fontLabel_) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.0f", prefs.danmakuFontScale * 100.0);
        fontLabel_->setText(uiFormat("弹幕字号：{0}%", {buf}));
    }
    if (areaLabel_) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.0f", prefs.danmakuArea * 100.0);
        areaLabel_->setText(uiFormat("弹幕显示区域：{0}%", {buf}));
    }
    if (danmakuSourceLabel_) {
        static const char* kNames[] = {"自动合并全部", "优先弹弹play", "优先中转源"};
        danmakuSourceLabel_->setText(uiText("弹幕源：") +
                                      uiText(kNames[prefs.danmakuSourceMode % 3]));
    }
    if (skipOutroLabel_) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.0f", prefs.skipOutroSec);
        skipOutroLabel_->setText(prefs.skipOutroSec <= 0.0 ? std::string("跳过片尾：关")
                                                           : uiFormat("跳过片尾：{0} 秒", {buf}));
    }
}

brls::View* PlayerSettingsActivity::createContentView() {
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidthPercentage(100);
    scroll->setHeightPercentage(100);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);

    auto* root = new brls::Box();
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(material::spaceXl, material::spaceXxl,
                     material::spaceXl, material::spaceXxl);

    auto* pageTitle = new LocalizedLabel();
    pageTitle->setId("secondary-page-title");
    pageTitle->setFontSize(typography::kHeadlineLarge);
    pageTitle->setMarginBottom(6.0f);
    pageTitle->setTextColor(primaryTextColor());
    pageTitle->setText("播放与弹幕设置");
    root->addView(pageTitle);

    summaryLabel_ = new LocalizedLabel();
    summaryLabel_->setFontSize(typography::kBodyMedium);
    summaryLabel_->setMarginBottom(14);
    summaryLabel_->setTextColor(secondaryTextColor());
    root->addView(summaryLabel_);

    auto change = [this](std::function<void(PlayerPreferences&)> mutate) {
        PlayerPreferences prefs = LocalStore::instance().playerPreferences();
        mutate(prefs);
        LocalStore::instance().savePlayerPreferences(prefs);
        refreshSummary();
    };

    auto* mute = makeSettingRow("静音：关", "切换保存的静音状态", [this, change]() {
        change([](PlayerPreferences& p) { p.muted = toggledMute(p.muted); });
        brls::Logger::info("Player settings mute {}",
                           LocalStore::instance().playerPreferences().muted ? "on" : "off");
    }, &muteLabel_);
    mute->setId("ps-mute");
    root->addView(mute);

    auto* opacity = makeSettingRow(
        "弹幕透明度：100%", "可选 10%-100%，步进 10%", [this, change]() {
            change([](PlayerPreferences& p) {
                p.danmakuOpacity = danmakuOpacityForIndex(
                    danmakuOpacityIndexFromValue(p.danmakuOpacity) + 1);
            });
            brls::Logger::info("Player settings opacity {:.0f}",
                               LocalStore::instance().playerPreferences().danmakuOpacity * 100.0);
        }, &opacityLabel_);
    opacity->setId("ps-opacity");
    root->addView(opacity);

    auto* speed = makeSettingRow(
        "弹幕速度：1.0x", "1.0x / 1.3x / 0.7x 循环", [this, change]() {
            change([](PlayerPreferences& p) {
                p.danmakuSpeed = danmakuSpeedForIndex(
                    danmakuSpeedIndexFromValue(p.danmakuSpeed) + 1);
            });
            brls::Logger::info("Player settings speed {:.1f}",
                               LocalStore::instance().playerPreferences().danmakuSpeed);
        }, &speedLabel_);
    speed->setId("ps-speed");
    root->addView(speed);

    auto* font = makeSettingRow(
        "弹幕字号：100%", "可选 50% / 75% / 100% / 125% / 150% / 175%", [this, change]() {
            change([](PlayerPreferences& p) {
                p.danmakuFontScale = danmakuFontScaleForIndex(
                    danmakuFontIndexFromValue(p.danmakuFontScale) + 1);
            });
            brls::Logger::info("Player settings font {:.0f}",
                               LocalStore::instance().playerPreferences().danmakuFontScale * 100.0);
        }, &fontLabel_);
    font->setId("ps-font");
    root->addView(font);

    auto* area = makeSettingRow(
        "弹幕显示区域：75%", "可选 25% / 50% / 75% / 100%", [this, change]() {
            change([](PlayerPreferences& p) {
                p.danmakuArea = danmakuAreaForIndex(danmakuAreaIndexFromValue(p.danmakuArea) + 1);
            });
            brls::Logger::info("Player settings area {:.0f}",
                               LocalStore::instance().playerPreferences().danmakuArea * 100.0);
        }, &areaLabel_);
    area->setId("ps-area");
    root->addView(area);

    auto* danmakuSource = makeSettingRow(
        "弹幕源：自动合并全部",
        "自动合并弹弹play、Animeko等全部可用源并去重，优先主源 / 优先中转源", [this, change]() {
            change([](PlayerPreferences& p) { p.danmakuSourceMode = (p.danmakuSourceMode + 1) % 3; });
            brls::Logger::info("Player settings danmaku source mode {}",
                               LocalStore::instance().playerPreferences().danmakuSourceMode);
        }, &danmakuSourceLabel_);
    danmakuSource->setId("ps-danmaku-source");
    root->addView(danmakuSource);

    auto* skipOutro = makeSettingRow(
        "跳过片尾：关", "关 / 30 秒 / 60 秒；接近结尾时自动跳一次", [this, change]() {
            change([](PlayerPreferences& p) {
                p.skipOutroSec = skipOutroSecondsForIndex(
                    (p.skipOutroSec > 0.0 ? (p.skipOutroSec < 45.0 ? 1 : 2) : 0) + 1);
            });
            brls::Logger::info("Player settings skip outro {:.0f}",
                               LocalStore::instance().playerPreferences().skipOutroSec);
        }, &skipOutroLabel_);
    skipOutro->setId("ps-skip-outro");
    root->addView(skipOutro);

    auto* reset = makeSettingRow(
        "恢复默认设置", "重置本页设置；播放界面的音量与亮度不会被重置",
        [this, change]() {
            confirmDestructive("恢复本页默认设置？播放界面的音量与亮度将保留。", [this, change]() {
                PlayerPreferences current = LocalStore::instance().playerPreferences();
                PlayerPreferences defaults;
                defaults.volume = current.volume;
                defaults.brightness = current.brightness;
                change([defaults](PlayerPreferences& p) { p = defaults; });
                brls::Logger::info("Player settings reset to defaults");
            }, "确认恢复");
        });
    reset->setId("ps-reset");
    root->addView(reset);

    refreshSummary();
    scroll->setContentView(root);
    auto* frame = new brls::AppletFrame(scroll);
    frame->setHeaderVisibility(brls::Visibility::GONE);
    frame->setFooterVisibility(brls::Visibility::VISIBLE);
    brls::Logger::info(
        "Player settings opened; typography headline={:.0f} title={:.0f} body={:.0f} label={:.0f}",
        typography::kHeadlineLarge, typography::kTitleMedium, typography::kBodyMedium,
        typography::kLabelMedium);
    return frame;
}

}  // namespace kazumi
