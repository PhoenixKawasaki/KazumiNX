#pragma once

#include <borealis.hpp>

#include "core/ui_icons.hpp"

namespace kazumi {

// A Label that explicitly selects the registered Material Icons font. The
// fallback keeps the text renderable if the font could not be loaded.
class IconLabel : public brls::Label {
public:
    explicit IconLabel(unsigned codepoint) {
        int iconFont = brls::Application::getFont("MaterialIcons");
        font = iconFont == brls::FONT_INVALID
                   ? brls::Application::getFont(brls::FONT_REGULAR)
                   : iconFont;
        setText(icons::utf8(codepoint));
    }
};

}  // namespace kazumi
