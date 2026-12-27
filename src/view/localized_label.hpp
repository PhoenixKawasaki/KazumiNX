#pragma once

#include <borealis.hpp>

#include "core/i18n.hpp"

namespace kazumi {

// Drop-in Label that translates built-in Simplified Chinese UI text on setText.
// User content (anime titles, usernames, search terms) that has no exact
// built-in entry is left untouched.
class LocalizedLabel : public brls::Label {
public:
    void setText(const std::string& text) override { brls::Label::setText(uiText(text)); }
};

}  // namespace kazumi
