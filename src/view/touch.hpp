#pragma once

#include <borealis.hpp>

namespace kazumi {

// Borealis only installs TapGestureRecognizer on its own Button/Recycler/
// SidebarItem views. Our Kazumi-styled cards/chips are Boxes with a
// registerClickAction (gamepad A only), so add the same recognizer explicitly.
// A drag is interrupted by the parent ScrollingFrame's ScrollGestureRecognizer,
// which keeps swipe-scrolling from accidentally opening a card.
inline void enableTouchTap(brls::View* view) {
    if (view) view->addGestureRecognizer(new brls::TapGestureRecognizer(view));
}

}  // namespace kazumi
