#include "pages/log_activity.hpp"

#include <fstream>
#include <functional>
#include <string>

#include "core/log_tail.hpp"
#include "core/ui_material.hpp"
#include "core/ui_typography.hpp"
#include "view/theme.hpp"
#include "view/touch.hpp"
#include "view/localized_label.hpp"

namespace kazumi {
namespace {

brls::Box* makeLogActionRow(const std::string& id, const std::string& text,
                            std::function<void()> onClick, brls::Label** outLabel = nullptr) {
    auto* row = new brls::Box();
    row->setAxis(brls::Axis::ROW);
    row->setAlignItems(brls::AlignItems::CENTER);
    row->setPadding(material::spaceMd, material::spaceLg, material::spaceMd, material::spaceLg);
    row->setMarginBottom(material::spaceSm);
    row->setCornerRadius(material::switchLogRowRadius);
    row->setHighlightCornerRadius(material::switchLogRowRadius);
    row->setBackgroundColor(surfaceRaisedColor());
    row->setBorderColor(outlineColor());
    row->setBorderThickness(1.0f);
    row->setFocusable(true);
    row->setHideHighlightBackground(true);
    row->setId(id);

    auto* label = new LocalizedLabel();
    label->setGrow(1.0f);
    label->setFontSize(typography::kBodyLarge);
    label->setTextColor(primaryTextColor());
    label->setText(text);
    row->addView(label);
    if (outLabel) *outLabel = label;

    row->registerClickAction([cb = std::move(onClick)](brls::View*) {
        cb();
        return true;
    });
    enableTouchTap(row);
    return row;
}

}  // namespace

void LogActivity::loadLogFile() {
    rawLog_.clear();
    std::string path = "sdmc:/switch/KazumiNX/last-run.log";
    std::ifstream file(path, std::ios::binary);
    if (file) {
        file.seekg(0, std::ios::end);
        const auto size = static_cast<size_t>(file.tellg());
        const size_t start = size > 65536 ? size - 65536 : 0;
        file.seekg(static_cast<std::streamoff>(start), std::ios::beg);
        std::string chunk((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
        rawLog_ = stripAnsiEscapes(tailLines(chunk, logLineLimitForIndex(lineLimitIndex_)));
    }
}

brls::View* LogActivity::createContentView() {
    loadLogFile();
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidthPercentage(100);
    scroll->setHeightPercentage(100);
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);
    scroll_ = scroll;

    auto* root = new brls::Box();
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(24, 28, 24, 28);

    auto* pageTitle = new LocalizedLabel();
    pageTitle->setId("secondary-page-title");
    pageTitle->setFontSize(typography::kHeadlineLarge);
    pageTitle->setMarginBottom(6.0f);
    pageTitle->setTextColor(primaryTextColor());
    pageTitle->setText("运行日志");
    root->addView(pageTitle);

    auto* subtitle = new LocalizedLabel();
    subtitle->setFontSize(typography::kBodyMedium);
    subtitle->setMarginBottom(material::spaceSm);
    subtitle->setTextColor(secondaryTextColor());
    subtitle->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    subtitle->setText("last-run.log · 用于问题排查");
    root->addView(subtitle);

    statusLabel_ = new LocalizedLabel();
    statusLabel_->setId("log-status");
    statusLabel_->setFontSize(typography::kBodySmall);
    statusLabel_->setMarginBottom(material::spaceMd);
    statusLabel_->setTextColor(secondaryTextColor());
    statusLabel_->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    statusLabel_->setText("正在读取日志...");
    root->addView(statusLabel_);

    root->addView(makeLogActionRow(
        "log-filter", "日志级别：全部",
        [this]() {
            static const char* kFilters[] = {"all", "warn", "error"};
            filterIndex_ = (filterIndex_ + 1) % 3;
            refreshLogBody();
            brls::Logger::info("Log filter changed to {}", kFilters[filterIndex_]);
        },
        &filterLabel_));

    root->addView(makeLogActionRow(
        "log-export", "导出当前筛选日志", [this]() {
            std::string payload = filterLogLines(rawLog_, filterIndex_);
            if (payload.empty()) payload = "当前级别没有日志。";
            std::ofstream out("sdmc:/switch/KazumiNX/last-log-export.txt",
                              std::ios::binary | std::ios::trunc);
            if (out) {
                out << payload;
                out.close();
                brls::Logger::info("Log exported bytes={} level={}", payload.size(), filterIndex_);
                if (statusLabel_) {
                    statusLabel_->setText(uiFormat("已导出 {0} 字节到 last-log-export.txt",
                                                   {std::to_string(payload.size())}));
                }
                brls::Logger::info("Log export status bytes={}", payload.size());
            } else {
                brls::Logger::warning(
                    "Log export failed path=sdmc:/switch/KazumiNX/last-log-export.txt");
                if (statusLabel_) statusLabel_->setText("导出失败，请检查存储空间");
            }
        }));

    root->addView(makeLogActionRow(
        "log-refresh", "刷新日志", [this]() {
            loadLogFile();
            refreshLogBody();
            brls::Logger::info("Log refreshed bytes={} level={}", rawLog_.size(), filterIndex_);
        }));

    root->addView(makeLogActionRow(
        "log-lines", "行数上限：120 行",
        [this]() {
            lineLimitIndex_ = (lineLimitIndex_ + 1) % 3;
            const size_t limit = logLineLimitForIndex(lineLimitIndex_);
            if (lineLimitLabel_) {
                lineLimitLabel_->setText(
                    uiFormat("行数上限：{0} 行", {std::to_string(limit)}));
            }
            loadLogFile();
            refreshLogBody();
            brls::Logger::info("Log lines changed to {}", limit);
        },
        &lineLimitLabel_));

    auto* bodyCard = new brls::Box();
    bodyCard->setAxis(brls::Axis::COLUMN);
    bodyCard->setPadding(material::spaceMd, material::spaceLg,
                         material::spaceMd, material::spaceLg);
    bodyCard->setMarginTop(material::spaceSm);
    bodyCard->setCornerRadius(material::switchLogRowRadius);
    bodyCard->setBackgroundColor(surfaceRaisedColor());
    bodyCard->setBorderColor(surfaceRaisedColor());
    bodyCard->setBorderThickness(1.0f);

    bodyLabel_ = new LocalizedLabel();
    bodyLabel_->setId("log-body");
    bodyLabel_->setFontSize(typography::kBodySmall);
    // Borealis Label::setLineHeight is a font-size multiplier, NOT pixels.
    bodyLabel_->setLineHeight(1.35f);
    bodyLabel_->setTextColor(primaryTextColor());
    bodyLabel_->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    bodyLabel_->setVerticalAlign(brls::VerticalAlign::TOP);
    bodyCard->addView(bodyLabel_);
    root->addView(bodyCard);

    refreshLogBody();

    scroll->setContentView(root);
    auto* frame = new brls::AppletFrame(scroll);
    frame->setHeaderVisibility(brls::Visibility::GONE);
    frame->setFooterVisibility(brls::Visibility::VISIBLE);
    brls::Logger::info("Log page opened bytes={}", rawLog_.size());
    return frame;
}

void LogActivity::refreshLogBody() {
    static const char* kFilterNames[] = {"全部", "警告+错误", "仅错误"};
    if (filterLabel_) {
        filterLabel_->setText(uiText("日志级别：") + uiText(kFilterNames[filterIndex_]));
    }
    if (!bodyLabel_) return;
    const std::string filtered = rawLog_.empty() ? std::string{} : filterLogLines(rawLog_, filterIndex_);
    const size_t lines = logLineCount(filtered);
    const size_t limit = logLineLimitForIndex(lineLimitIndex_);
    if (rawLog_.empty()) {
        bodyLabel_->setText("暂无日志内容。");
    } else if (filtered.empty()) {
        bodyLabel_->setText("当前级别没有日志。");
    } else {
        bodyLabel_->setText(filtered);
    }
    brls::Logger::info("Log filter result level={} bytes={}", filterIndex_, filtered.size());
    if (statusLabel_) {
        statusLabel_->setText(uiFormat("显示 {0} 行 · 上限 {1} 行",
                                       {std::to_string(lines), std::to_string(limit)}));
    }
    brls::Logger::info("Log status lines={} limit={}", lines, limit);
}

}  // namespace kazumi
