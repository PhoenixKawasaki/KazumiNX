#pragma once

#include <borealis.hpp>

#include <atomic>
#include <memory>
#include <string>

namespace kazumi {

// Secondary (pushActivity) pages: About/licences and video-source management.
class AboutActivity : public brls::Activity {
public:
    brls::View* createContentView() override;
    void onContentAvailable() override {}
};

class RuleManagerActivity : public brls::Activity {
public:
    ~RuleManagerActivity() override { *alive_ = false; }
    brls::View* createContentView() override;
    void onContentAvailable() override {}

private:
    brls::Label* statusLabel_ = nullptr;
    brls::Label* installedLabel_ = nullptr;
    bool busy_ = false;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
    void refreshInstalledLabel();
    void setBusy(bool busy, const std::string& status);
};

}  // namespace kazumi
