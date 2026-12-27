#include "pages/emoji_preview_activity.hpp"

#include <chrono>

#include "view/danmaku_overlay.hpp"
#include "view/localized_label.hpp"

namespace kazumi {
namespace {

void addCaption(brls::Box* root, const std::string& text) {
    auto* label = new LocalizedLabel();
    label->setFontSize(17.0f);
    label->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    label->setTextColor(nvgRGB(150, 204, 229));
    label->setMarginTop(7.0f);
    label->setMarginBottom(1.0f);
    label->setText(text);
    root->addView(label);
}

void addLine(brls::Box* root, const std::string& text, float fontSize = 26.0f,
             brls::HorizontalAlign align = brls::HorizontalAlign::LEFT) {
    auto* label = new LocalizedLabel();
    label->setFontSize(fontSize);
    label->setWidthPercentage(100);
    label->setHorizontalAlign(align);
    label->setSingleLine(true);
    label->setTextColor(nvgRGB(245, 247, 252));
    label->setText(text);
    root->addView(label);
}

}  // namespace

namespace {

class DanmakuEmojiPreviewView : public brls::View {
public:
    DanmakuEmojiPreviewView() {
        setWidthPercentage(100);
        setHeightPercentage(100);
        setFocusable(false);
        setHideHighlight(true);
        std::vector<DanmakuEntry> entries;
        auto add = [&](const std::string& message, uint32_t color) {
            DanmakuEntry entry;
            entry.time = 0.0;
            entry.type = 5; // fixed top: t=0..80s, deterministic centered rows
            entry.colorRgb = color;
            entry.message = message;
            entry.source = "fixture";
            entries.push_back(std::move(entry));
        };
        add("弹幕复合：✋🏽 👍🏽 🇨🇳 🇯🇵 1️⃣ 2️⃣ ✊🏿", 0xFFFFFF);
        add("ZWJ：👩‍💻 👨‍👩‍👧‍👦 🏳️‍🌈 ❤️‍🔥 🏴󠁧󠁢󠁥󠁮󠁧󠁿", 0xFFFF80);
        add("单码点仍彩色：😁😂🎭💀🐱🦋🐘 · 中文与 English 混排", 0x80FFFF);
        add("呈现：© 文本；©️ 彩色；❤ 文本；❤️ 彩色", 0xFFFFFF);
        add("截断与滚动宽度：肤色✋🏽 国旗🇨🇳 家庭👨‍👩‍👧‍👦 职业👩‍💻 彩虹🏳️‍🌈 结尾😁", 0x90FF90);
        overlay_.setEntries(std::move(entries));
        overlay_.setSpeedScale(0.05f);
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style, brls::FrameContext*) override {
        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height);
        nvgFillColor(vg, nvgRGB(34, 54, 76));
        nvgFill(vg);
        const double t = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - started_).count();
        if (!primed_) {
            primed_ = true;
            overlay_.draw(vg, x, y, width, height, 0.0, true); // cursor starts at t=0 entries
        }
        if (!logged_) {
            logged_ = true;
            brls::Logger::info("[EmojiLab] composite danmaku draw t={} entries={}", t,
                               overlay_.totalCount());
        }
        overlay_.draw(vg, x, y, width, height, t, true);
    }

private:
    DanmakuOverlay overlay_;
    bool logged_ = false;
    bool primed_ = false;
    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
};

}  // namespace

brls::View* DanmakuEmojiPreviewActivity::createContentView() {
    brls::Logger::info("[EmojiLab] composite danmaku preview ready");
    return new DanmakuEmojiPreviewView();
}

brls::View* EmojiPreviewActivity::createContentView() {
    auto* scroll = new brls::ScrollingFrame();
    scroll->setWidthPercentage(100);
    scroll->setHeightPercentage(100);
    scroll->setBackgroundColor(nvgRGB(20, 27, 42));

    auto* root = new brls::Box();
    root->setId("emoji-global-lab");
    root->setAxis(brls::Axis::COLUMN);
    root->setPadding(26.0f, 46.0f, 26.0f, 46.0f);
    root->setWidthPercentage(100);

    auto* header = new LocalizedLabel();
    header->setFontSize(34.0f);
    header->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    header->setTextColor(nvgRGB(255, 220, 115));
    header->setMarginBottom(3.0f);
    header->setText("全局彩色 emoji · Borealis Label 验收 😁🎉");
    root->addView(header);

    addCaption(root, "1  普通 Label · 左对齐单行 · 中文、ASCII、emoji 混合");
    addLine(root, "全局生效：普通文字与彩色表情 😁😂🎉🐱🦋🐘，汉字仍用原字体。");

    addCaption(root, "2  CENTER 对齐 · 整行宽度 100% · 彩色 emoji 计入实际宽度");
    addLine(root, "今天也要开心 😁❤️✋", 27.0f, brls::HorizontalAlign::CENTER);

    addCaption(root, "3  RIGHT 对齐 · 彩色 emoji 在行尾");
    addLine(root, "右对齐：表情在末尾 😭🔥😍", 27.0f, brls::HorizontalAlign::RIGHT);

    addCaption(root, "4  Unicode 呈现选择：无 VS16 的文本符号保持文字；带 VS16 才彩色");
    addLine(root,
        "© 文本；©\xEF\xB8\x8F 彩色；™ 文本；™\xEF\xB8\x8F 彩色；❤ 文本；❤\xEF\xB8\x8F 彩色；"
        "‼ 文本；‼\xEF\xB8\x8F 彩色",
        25.0f);

    addCaption(root, "4b 复合 emoji：肤色、国旗、ZWJ、VS16 序列、keycap、tag 国旗均为一个彩色单元");
    addLine(root,
        "复合序列：✋🏽 👍🏽 🇨🇳 🇯🇵 1️⃣ 2️⃣ 👩‍💻 👨‍👩‍👧‍👦 🏳️‍🌈 ❤️‍🔥 🏴󠁧󠁢󠁥󠁮󠁧󠁿 ✊🏿",
        25.0f);

    addCaption(root, "5  SINGLE LINE + 固定宽度截断：按 emoji run 计算省略号位置");
    {
        auto* label = new LocalizedLabel();
        label->setId("emoji-lab-truncated");
        label->setFontSize(26.0f);
        label->setWidth(950.0f);
        label->setSingleLine(true);
        label->setTextColor(nvgRGB(245, 247, 252));
        label->setText("截断示例：家庭👨‍👩‍👧‍👦 国旗🇨🇳 到此一游😁后面还有很多文字需要省略号截断，绝不能越过右侧边界，也不能拆开彩色表情或复合序列……");
        root->addView(label);
    }

    addCaption(root, "6  自动换行 · 固定宽度 · 混合宽度参与折行和逐行对齐");
    {
        auto* label = new LocalizedLabel();
        label->setId("emoji-lab-wrapped");
        label->setFontSize(25.0f);
        label->setWidth(980.0f);
        label->setHorizontalAlign(brls::HorizontalAlign::LEFT);
        label->setLineHeight(1.12f);
        label->setTextColor(nvgRGB(245, 247, 252));
        label->setText("自动换行：中文与 emoji 混排会正确测量宽度，🎉🚀✨ 不应该重叠或越界。English words stay together alongside 😁😂 and another long tail，复合序列 👩‍💻 🇨🇳 👨‍👩‍👧‍👦 也要整体折行，直到超过固定宽度后自动折到下一行。再来一些文字确保出现第三行 😭💀🔥。");
        root->addView(label);
    }

    addCaption(root, "7  超宽 Label 滚动动画路径 · 字符与图案使用同一套混合宽度");
    {
        auto* label = new LocalizedLabel();
        label->setId("emoji-lab-scroll");
        label->setFontSize(26.0f);
        label->setWidth(760.0f);
        label->setSingleLine(true);
        label->setAnimated(true);
        label->setTextColor(nvgRGB(245, 247, 252));
        label->setText("滚动动画：过长标题应完整滚动 😁😂🎉🐱🦋🐘🦉 后面还有被裁掉但滚动可见的文字，最终回到起点继续循环。");
        root->addView(label);
    }

    addCaption(root, "8  原生 brls::Button 内的 Label · 与普通标签共用同一条全局路径");
    {
        auto* button = new brls::Button();
        button->setId("emoji-lab-button");
        button->setWidth(760.0f);
        button->setMarginTop(5.0f);
    button->setText(uiText("原生按钮：全局彩色 😁🎉🚀"));
        root->addView(button);
    }

    scroll->setContentView(root);
    brls::Logger::info("[EmojiLab] global Label preview ready");
    return scroll;
}

}  // namespace kazumi
