#pragma once

#include <borealis.hpp>

namespace kazumi {

class PlayerSettingsActivity : public brls::Activity {
public:
    brls::View* createContentView() override;
    void onContentAvailable() override {}

private:
    void refreshSummary();

    brls::Label* summaryLabel_ = nullptr;
    brls::Label* muteLabel_ = nullptr;
    brls::Label* opacityLabel_ = nullptr;
    brls::Label* speedLabel_ = nullptr;
    brls::Label* fontLabel_ = nullptr;
    brls::Label* areaLabel_ = nullptr;
    brls::Label* brightnessLabel_ = nullptr;
    brls::Label* danmakuSourceLabel_ = nullptr;
    brls::Label* skipIntroLabel_ = nullptr;
    brls::Label* skipOutroLabel_ = nullptr;
    brls::Label* subtitleLabel_ = nullptr;
};

}  // namespace kazumi
