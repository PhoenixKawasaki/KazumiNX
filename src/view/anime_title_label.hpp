#pragma once

#include <atomic>
#include <memory>
#include <string>

#include <borealis.hpp>

#include "core/bangumi.hpp"

namespace kazumi {

// Anime title label anchored to the interface language. In English mode an
// uncached title is resolved in the background from Animeko metadata, then
// refreshed in place. All labels asking for the same subject share one request.
class AnimeTitleLabel : public brls::Label {
public:
    AnimeTitleLabel();
    ~AnimeTitleLabel() override;

    void setAnime(const BangumiItem& item);

private:
    void refresh();
    void applyEnglishTitle(const std::string& title);

    BangumiItem item_;
    std::string englishTitle_;
    std::shared_ptr<std::atomic<bool>> alive_ =
        std::make_shared<std::atomic<bool>>(true);
};

}  // namespace kazumi
