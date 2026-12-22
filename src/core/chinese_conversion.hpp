#pragma once

#include <string>

namespace kazumi {

// Local Traditional -> Simplified Chinese conversion for danmaku text.
// Uses the OpenCC TSCharacters mapping (one-character conversion), so it is
// safe for mixed-script comments and does not depend on a remote conversion
// parameter. Unmapped characters and ASCII are left untouched.
std::string toSimplifiedChinese(const std::string& text);

}  // namespace kazumi
