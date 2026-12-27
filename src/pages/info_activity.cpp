#include "pages/info_activity.hpp"

#include <dirent.h>
#include <sys/stat.h>

#include <functional>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/bangumi.hpp"
#include "core/curl_http.hpp"
#include "core/rule_engine.hpp"
#include "core/rule_update.hpp"
#include "core/ui_material.hpp"
#include "core/ui_typography.hpp"
#include "core/worker.hpp"
#include "view/theme.hpp"
#include "view/touch.hpp"
#include "view/localized_label.hpp"

namespace kazumi {
namespace {

// Same regular HeadlineLarge typography as the main first-level pages.
void addSecondaryPageTitle(brls::Box* root, const std::string& text) {
    auto* title = new LocalizedLabel();
    title->setId("secondary-page-title");
    title->setFontSize(typography::kHeadlineLarge);
    title->setTextColor(primaryTextColor());
    title->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    title->setMarginBottom(6.0f);
    title->setText(text);
    root->addView(title);
}

std::string readBundledText(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

brls::Label* addInfoText(brls::Box* parent, const std::string& text, float fontSize,
                         NVGcolor color, float marginTop = 0.0f) {
    auto* label = new LocalizedLabel();
    label->setFontSize(fontSize);
    label->setTextColor(color);
    label->setSingleLine(false);
    label->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    label->setMarginTop(marginTop);
    label->setText(text);
    parent->addView(label);
    return label;
}

brls::Box* makeInfoRow(const std::string& id, const std::string& title,
                       const std::string& subtitle, std::function<void()> onClick) {
    auto* row = new brls::Box(brls::Axis::ROW);
    row->setId(id);
    row->setAlignItems(brls::AlignItems::CENTER);
    row->setPadding(material::rowPaddingV, material::rowPaddingH, material::rowPaddingV,
                    material::rowPaddingH);
    row->setMarginBottom(material::rowMarginBottom);
    row->setBackgroundColor(surfaceRaisedColor());
    row->setBorderColor(outlineColor());
    row->setBorderThickness(1.0f);
    row->setFocusable(true);
    row->setHideHighlightBackground(true);
    auto* col = new brls::Box(brls::Axis::COLUMN);
    col->setGrow(1.0f);
    auto* titleLabel = new LocalizedLabel();
    titleLabel->setFontSize(material::rowTitleFontSize);
    titleLabel->setTextColor(primaryTextColor());
    titleLabel->setText(title);
    col->addView(titleLabel);
    if (!subtitle.empty()) {
        auto* sub = new LocalizedLabel();
        sub->setFontSize(material::rowSubtitleFontSize);
        sub->setMarginTop(material::rowSubtitleGap);
        sub->setTextColor(secondaryTextColor());
        sub->setText(subtitle);
        col->addView(sub);
    }
    row->addView(col);
    row->registerClickAction([cb = std::move(onClick)](brls::View*) {
        cb();
        return true;
    });
    enableTouchTap(row);
    return row;
}

void showLongTextDialog(const std::string& heading, const std::string& path) {
    std::string body = readBundledText(path);
    if (body.empty()) body = uiText("此许可证资源未找到：") + path;
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidth(680);
    scroll->setHeight(500);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::NATURAL);
    auto* content = new brls::Box(brls::Axis::COLUMN);
    content->setWidth(680);
    content->setPadding(24, 24, 24, 24);
    auto* title = new LocalizedLabel();
    title->setFontSize(typography::kTitleLarge);
    title->setTextColor(primaryTextColor());
    title->setSingleLine(false);
    title->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    title->setText(heading);
    title->setMarginBottom(12.0f);
    content->addView(title);
    auto* text = addInfoText(content, body, typography::kLabelMedium, primaryTextColor());
    text->setId("license-dialog-body");
    scroll->setContentView(content);
    auto* dialog = new brls::Dialog(scroll);
    dialog->addButton(uiText("关闭"), []() {});
    dialog->open();
}

}  // namespace

brls::View* AboutActivity::createContentView() {
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidthPercentage(100);
    scroll->setHeightPercentage(100);
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(24, 28, 24, 28);

    addSecondaryPageTitle(root, "关于 KazumiNX");
    addInfoText(root,
                uiText("作者：Kazumi contributors / Animeko contributors / PhoenixKawasaki") +
                    "\n" + uiText("版本：") + KAZUMI_VERSION,
                typography::kBodyMedium, secondaryTextColor(), 6.0f);
    addInfoText(root, uiText("移植作者项目仓库") + "\nhttps://github.com/PhoenixKawasaki/KazumiNX",
                typography::kTitleSmall, accentColor(), 18.0f)->setId("about-author-site");
    addInfoText(root, uiText("源项目 · Kazumi") + "\nhttps://github.com/Predidit/Kazumi",
                typography::kBodyLarge, primaryTextColor(), 14.0f)->setId("about-source-kazumi");
    addInfoText(root, uiText("参考项目 · Animeko") + "\nhttps://github.com/open-ani/ani",
                typography::kBodyLarge, primaryTextColor(), 10.0f)->setId("about-ref-animeko");
    addInfoText(root, uiText("参考项目 · wiliwili") + "\nhttps://github.com/xfangfang/wiliwili",
                typography::kBodyLarge, primaryTextColor(), 10.0f)->setId("about-ref-wiliwili");
    // Use the same section-heading typography/rhythm as the main pages and
    // keep the list rows on their standard row spacing below it.
    auto* licenseHeading =
        addInfoText(root, "开源许可与第三方组件", typography::kBodyLarge, accentColor(), 18.0f);
    licenseHeading->setId("about-license-title");
    licenseHeading->setMarginBottom(material::spaceSm);

    struct LicenseEntry { const char* id; const char* title; const char* file; };
    static const LicenseEntry entries[] = {
        {"license-kazumi", "Kazumi · GNU General Public License v3.0", "Kazumi-GPL-3.0.txt"},
        {"license-animeko", "Animeko · GNU Affero General Public License v3.0", "Animeko-AGPL-3.0.txt"},
        {"license-wiliwili", "wiliwili · GNU General Public License v3.0", "wiliwili-GPL-3.0.txt"},
        {"license-borealis", "Borealis · Apache License 2.0 / NOTICE", "Borealis-Apache-2.0.txt"},
        {"license-opencc", "OpenCC · Apache License 2.0", "OpenCC-Apache-2.0.txt"},
        {"license-material", "Material Icons · Apache License 2.0", "MaterialIcons-Apache-2.0.txt"},
        {"license-noto-emoji", "Noto Emoji · SIL Open Font License 1.1", "NotoEmoji-OFL.txt"},
        {"license-sourcehan", "Source Han Sans / Noto CJK 字体 · SIL OFL 1.1", "SourceHanSans-OFL.txt"},
        {"license-nanovg", "NanoVG · zlib License", "NanoVG-zlib.txt"},
        {"license-fmt", "{fmt} · MIT License", "fmt-MIT.txt"},
        {"license-libromfs", "libromfs · MIT License", "libromfs-MIT.txt"},
        {"license-tweeny", "tweeny · MIT License", "tweeny-MIT.txt"},
        {"license-yoga", "Yoga · MIT License", "Yoga-MIT.txt"},
        {"license-pulsar", "switch-libpulsar · MIT License", "SwitchPulsar-LICENSE.md"},
        {"license-notices", "运行时媒体/网络/加密组件许可说明", "THIRD_PARTY_NOTICES.txt"},
    };
    for (const auto& entry : entries) {
        const std::string title = entry.title;
        const std::string file = entry.file;
        root->addView(makeInfoRow(entry.id, title, "查看完整许可证", [title, file]() {
            showLongTextDialog(title, "romfs:/licenses/" + file);
        }));
    }
    scroll->setContentView(root);
    auto* frame = new brls::AppletFrame(scroll);
    frame->setHeaderVisibility(brls::Visibility::GONE);
    frame->setFooterVisibility(brls::Visibility::VISIBLE);
    return frame;
}

void RuleManagerActivity::refreshInstalledLabel() {
    if (!installedLabel_) return;
    const int imported = countRuleFiles("sdmc:/switch/KazumiNX/rules");
    const int builtin = countRuleFiles("romfs:/rules");
    installedLabel_->setText(uiFormat("SD 已导入 {0} 条 · 内置 {1} 条",
                                      {std::to_string(imported), std::to_string(builtin)}));
}

void RuleManagerActivity::setBusy(bool busy, const std::string& status) {
    busy_ = busy;
    if (statusLabel_) statusLabel_->setText(status);
}

brls::View* RuleManagerActivity::createContentView() {
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidthPercentage(100);
    scroll->setHeightPercentage(100);
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(24, 28, 24, 28);

    // Match the regular first-level page titles used by the main tabs.
    addSecondaryPageTitle(root, "视频源规则");
    addInfoText(root,
                "来源：Predidit/KazumiRules。在线更新会先拉取 index.json，再逐条校验并导入为 SD 规则；内置规则保持只读回退。",
                typography::kLabelMedium, secondaryTextColor(), 4.0f);
    installedLabel_ = new LocalizedLabel();
    installedLabel_->setId("rule-installed");
    installedLabel_->setFontSize(typography::kBodyMedium);
    installedLabel_->setTextColor(secondaryTextColor());
    installedLabel_->setMarginTop(8.0f);
    installedLabel_->setMarginBottom(8.0f);
    root->addView(installedLabel_);
    refreshInstalledLabel();

    statusLabel_ = new LocalizedLabel();
    statusLabel_->setId("rule-status");
    statusLabel_->setFontSize(typography::kBodyMedium);
    statusLabel_->setTextColor(secondaryTextColor());
    statusLabel_->setMarginBottom(10.0f);
    statusLabel_->setText("空闲：选择在线更新，或导入自己的规则");
    root->addView(statusLabel_);

    root->addView(makeInfoRow(
        "rules-update-online", "在线更新视频源规则",
        "从官方 GitHub / GitCode 镜像拉取最新目录；无效条目跳过，成功项保存到 SD", [this]() {
            if (busy_) return;
            busy_ = true;
            setBusy(true, "正在获取 KazumiRules 目录...");
            auto alive = alive_;
            TaskWorker::instance().post([this, alive]() {
                if (!*alive) return;
                CurlHttpClient http;
                const std::string bases[] = {
                    "https://raw.githubusercontent.com/Predidit/KazumiRules/main/",
                    "https://raw.gitcode.com/gh_mirrors/ka/KazumiRules/raw/main/",
                    "https://ghfast.top/https://raw.githubusercontent.com/Predidit/KazumiRules/main/",
                    "https://gh-proxy.org/https://raw.githubusercontent.com/Predidit/KazumiRules/main/",
                };
                std::string indexText;
                std::string workingBase;
                for (const auto& base : bases) {
                    HttpRequest req;
                    req.url = base + "index.json";
                    req.timeoutSec = 10;
                    req.headers = {{"Accept", "application/json"}, {"User-Agent", "KazumiNX/" KAZUMI_VERSION}};
                    const HttpResponse resp = http.send(req);
                    if (resp.ok() && !parseRuleIndexNames(resp.body).empty()) {
                        indexText = resp.body;
                        workingBase = base;
                        break;
                    }
                }
                const auto names = parseRuleIndexNames(indexText);
                int okCount = 0;
                int failCount = 0;
                std::string firstError;
                for (const auto& name : names) {
                    if (!*alive) return;
                    bool saved = false;
                    for (const auto& base : bases) {
                        const std::string url = base == workingBase ? base : base;
                        HttpRequest req;
                        req.url = url + name + ".json";
                        req.timeoutSec = 10;
                        req.headers = {{"Accept", "application/json"}, {"User-Agent", "KazumiNX/" KAZUMI_VERSION}};
                        const HttpResponse resp = http.send(req);
                        if (!resp.ok()) continue;
                        std::string error;
                        if (installRuleFromText("sdmc:/switch/KazumiNX/rules", resp.body, nullptr, &error)) {
                            saved = true;
                            ++okCount;
                            break;
                        }
                        if (firstError.empty()) firstError = error;
                    }
                    if (!saved) ++failCount;
                }
                if (!*alive) return;
                const std::string summary =
                    names.empty() ? "在线更新失败：无法获取有效的 KazumiRules 目录，请检查网络/代理"
                                  : uiFormat("在线更新完成：成功 {0} 条，失败 {1} 条{2}",
                                             {std::to_string(okCount), std::to_string(failCount),
                                              firstError.empty() ? std::string{}
                                                                 : "（" + firstError + "）"});
                brls::sync([this, alive, summary]() {
                    if (!*alive) return;
                    busy_ = false;
                    setBusy(false, summary);
                    refreshInstalledLabel();
                });
            });
        }));

    root->addView(makeInfoRow(
        "rules-import-dir", "导入 SD 卡中的规则文件",
        "将 .json 规则放入 sdmc:/switch/KazumiNX/import/ 后点此校验导入", [this]() {
            mkdir("sdmc:/switch/KazumiNX/import", 0777);
            mkdir("sdmc:/switch/KazumiNX/rules", 0777);
            int okCount = 0;
            int failCount = 0;
            std::string firstError;
            DIR* dp = opendir("sdmc:/switch/KazumiNX/import");
            if (dp) {
                while (struct dirent* ent = readdir(dp)) {
                    std::string name(ent->d_name);
                    if (name.size() <= 5 || name == "index.json" ||
                        name.compare(name.size() - 5, 5, ".json") != 0)
                        continue;
                    const std::string text = readBundledText("sdmc:/switch/KazumiNX/import/" + name);
                    std::string error;
                    if (installRuleFromText("sdmc:/switch/KazumiNX/rules", text, nullptr, &error))
                        ++okCount;
                    else {
                        ++failCount;
                        if (firstError.empty()) firstError = error;
                    }
                }
                closedir(dp);
            }
            const std::string summary =
                okCount == 0 && failCount == 0
                    ? uiText("import 文件夹没有 JSON 规则；请先复制规则文件再重试")
                    : uiFormat("SD 导入完成：成功 {0} 条，失败 {1} 条{2}",
                               {std::to_string(okCount), std::to_string(failCount),
                                firstError.empty() ? std::string{} : "（" + firstError + "）"});
            setBusy(false, summary);
            refreshInstalledLabel();
        }));

    root->addView(makeInfoRow(
        "rules-import-url", "从规则链接导入",
        "输入以 http(s):// 开头的 JSON 直链，校验后保存到 SD（可覆盖同名自定义规则）", [this]() {
            if (busy_) return;
            auto alive = alive_;
            brls::Application::getImeManager()->openForText(
                [this, alive](std::string url) {
                    if (!*alive || url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
                        if (*alive) setBusy(false, "链接必须以 http:// 或 https:// 开头");
                        return;
                    }
                    busy_ = true;
                    setBusy(true, "正在下载并校验规则...");
                    TaskWorker::instance().post([this, alive, url]() {
                        if (!*alive) return;
                        CurlHttpClient http;
                        HttpRequest req;
                        req.url = url;
                        req.timeoutSec = 15;
                        req.headers = {{"Accept", "application/json"}, {"User-Agent", "KazumiNX/" KAZUMI_VERSION}};
                        const HttpResponse resp = http.send(req);
                        std::string installed;
                        std::string error;
                        const bool ok = resp.ok() &&
                            installRuleFromText("sdmc:/switch/KazumiNX/rules", resp.body, &installed, &error);
                        if (!resp.ok()) error = resp.error.empty() ? "HTTP " + std::to_string(resp.statusCode) : resp.error;
                        const std::string summary =
                            ok ? uiFormat("已导入规则：{0}（重新进入番剧详情后生效）", {installed})
                               : uiFormat("规则导入失败：{0}",
                                          {error.empty() ? uiText("无效规则") : error});
                        brls::sync([this, alive, summary]() {
                            if (!*alive) return;
                            busy_ = false;
                            setBusy(false, summary);
                            refreshInstalledLabel();
                        });
                    });
                }, uiText("从链接导入视频源规则"), uiText("输入 JSON 规则直链"), 512, "");
        }));

    scroll->setContentView(root);
    auto* frame = new brls::AppletFrame(scroll);
    frame->setHeaderVisibility(brls::Visibility::GONE);
    frame->setFooterVisibility(brls::Visibility::VISIBLE);
    return frame;
}

}  // namespace kazumi
