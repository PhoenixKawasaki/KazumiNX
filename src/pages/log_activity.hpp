#pragma once

#include <borealis.hpp>

#include <atomic>
#include <memory>
#include <string>

namespace kazumi {

class LogActivity : public brls::Activity {
public:
    ~LogActivity() override { *alive_ = false; }

    brls::View* createContentView() override;
    void onContentAvailable() override {}

private:
    void loadLogFile();
    void refreshLogBody();

    std::string rawLog_;
    brls::Label* bodyLabel_ = nullptr;
    brls::Label* filterLabel_ = nullptr;
    brls::Label* statusLabel_ = nullptr;
    brls::ScrollingFrame* scroll_ = nullptr;
    brls::Label* lineLimitLabel_ = nullptr;
    int filterIndex_ = 0;
    int lineLimitIndex_ = 0;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

}  // namespace kazumi
