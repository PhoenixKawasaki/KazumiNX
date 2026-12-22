#pragma once

#include <borealis.hpp>

namespace kazumi {

// Fixture-only visual acceptance page for the global Borealis Label color-emoji
// renderer. Opened by creating sdmc:/switch/KazumiNX/start_emoji_lab.txt.
class EmojiPreviewActivity : public brls::Activity {
public:
    brls::View* createContentView() override;
};

// Fixture-only direct DanmakuOverlay acceptance page. Exercises the actual
// colored-sprite + silhouette-shadow danmaku path with synthetic composites.
class DanmakuEmojiPreviewActivity : public brls::Activity {
public:
    brls::View* createContentView() override;
};

}  // namespace kazumi
