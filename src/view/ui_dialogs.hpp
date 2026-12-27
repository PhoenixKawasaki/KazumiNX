#pragma once

#include <borealis.hpp>

#include <functional>
#include <string>

#include "core/i18n.hpp"

namespace kazumi {

// Destructive actions must be explicitly confirmed. The first button (default
// focus) is always Cancel; the destructive action is the second button.
inline void confirmDestructive(const std::string& message, std::function<void()> onConfirm,
                               const std::string& confirmLabel = "确认") {
    auto* dialog = new brls::Dialog(uiText(message));
    dialog->addButton(uiText("取消"), []() {});
    dialog->addButton(uiText(confirmLabel), std::move(onConfirm));
    dialog->open();
}

}  // namespace kazumi
