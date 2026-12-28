#pragma once

#include <borealis.hpp>

#include <functional>
#include <string>

#include "core/i18n.hpp"
#include "core/store.hpp"

namespace kazumi {

// Shows any notices collected while loading settings/profiles. The callback
// runs immediately when there is nothing to show, otherwise after the user
// acknowledges the dialog. Dialog creation is deferred to the next UI tick so
// this is safe to call right after pushing the first Activity.
inline void showStartupNotices(std::function<void()> onDone = {}) {
    const std::vector<std::string> notices = LocalStore::instance().startupNotices();
    if (notices.empty()) {
        if (onDone) onDone();
        return;
    }
    LocalStore::instance().clearStartupNotices();
    std::string message;
    for (const auto& notice : notices) {
        if (!message.empty()) message += "\n\n";
        message += uiText(notice);
    }
    brls::sync([message = std::move(message), onDone = std::move(onDone)]() {
        auto* dialog = new brls::Dialog(message);
        dialog->addButton(uiText("确定"), [onDone = std::move(onDone)]() {
            if (onDone) onDone();
        });
        dialog->open();
    });
}

}  // namespace kazumi
