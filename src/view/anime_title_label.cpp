#include "view/anime_title_label.hpp"

#include <atomic>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/anime_title.hpp"
#include "core/curl_http.hpp"
#include "core/i18n.hpp"
#include "core/store.hpp"
#include "core/worker.hpp"

namespace kazumi {
namespace {

struct TitleWaiter {
    std::shared_ptr<std::atomic<bool>> alive;
    std::function<void(const std::string&)> apply;
};

// Subject-id deduplication lives for the whole process. A grid can create the
// same cover in more than one place (home, search, related entries); only one
// metadata request should be sent for that subject at a time.
std::mutex& titleMutex() {
    static std::mutex mutex;
    return mutex;
}

std::unordered_map<int, std::vector<TitleWaiter>>& titleWaiters() {
    static std::unordered_map<int, std::vector<TitleWaiter>> waiters;
    return waiters;
}

std::unordered_set<int>& titlesInFlight() {
    static std::unordered_set<int> ids;
    return ids;
}

void requestEnglishTitle(int subjectId, const std::shared_ptr<std::atomic<bool>>& alive,
                         std::function<void(const std::string&)> apply) {
    {
        std::lock_guard<std::mutex> lock(titleMutex());
        titleWaiters()[subjectId].push_back(TitleWaiter{alive, std::move(apply)});
        if (!titlesInFlight().insert(subjectId).second) return;
    }

    TaskWorker::instance().post(
        [subjectId]() {
            CurlHttpClient http;
            std::string error;
            const std::string title = fetchAnimekoEnglishTitle(http, subjectId, &error);
            if (title.empty()) {
                brls::Logger::debug("English title subject-{} unavailable: {}", subjectId,
                                    error);
            }

            std::vector<TitleWaiter> waiters;
            {
                std::lock_guard<std::mutex> lock(titleMutex());
                const auto it = titleWaiters().find(subjectId);
                if (it != titleWaiters().end()) {
                    waiters = std::move(it->second);
                    titleWaiters().erase(it);
                }
                titlesInFlight().erase(subjectId);
            }
            if (waiters.empty() || title.empty()) return;

            // Persist and update Borealis labels on the UI thread. This also
            // serializes store writes with the rest of the UI settings.
            brls::sync([subjectId, title, waiters = std::move(waiters)]() {
                LocalStore::instance().setEnglishTitle(subjectId, title);
                for (const auto& waiter : waiters) {
                    if (waiter.alive && waiter.alive->load() && waiter.apply) {
                        waiter.apply(title);
                    }
                }
            });
        },
        true);
}

}  // namespace

AnimeTitleLabel::AnimeTitleLabel() = default;

AnimeTitleLabel::~AnimeTitleLabel() { alive_->store(false); }

void AnimeTitleLabel::setAnime(const BangumiItem& item) {
    item_ = item;
    refresh();

    // Always try the canonical metadata alias in English mode, even when the
    // raw title is already Latin: a romaji name may still have a better English
    // alias, and the detail page resolves through the same alias path.
    if (uiLanguage() != UiLanguage::English || item_.id <= 0 || !englishTitle_.empty()) {
        return;
    }

    const auto alive = alive_;
    requestEnglishTitle(item_.id, alive, [this, alive](const std::string& title) {
        if (!alive->load()) return;
        applyEnglishTitle(title);
    });
}

void AnimeTitleLabel::refresh() {
    englishTitle_ = LocalStore::instance().englishTitle(item_.id);
    brls::Label::setText(displayAnimeTitle(item_, englishTitle_));
}

void AnimeTitleLabel::applyEnglishTitle(const std::string& title) {
    englishTitle_ = title;
    brls::Label::setText(displayAnimeTitle(item_, englishTitle_));
}

}  // namespace kazumi
