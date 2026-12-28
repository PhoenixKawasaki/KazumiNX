#pragma once

#include <string>
#include <vector>

namespace kazumi {

// A local account on the Switch system. The id is the same across both
// KazumiNX and wiliwili for the same system user (nx-<32 hex uid digits>).
struct SwitchLocalAccount {
    std::string id;
    std::string nickname;
};

// Returns the Switch system's local accounts (at most 8). On non-Switch or
// when the account service is unavailable, returns an empty list so callers
// can fall back to the single default profile.
std::vector<SwitchLocalAccount> listSwitchAccounts();

// The account selected at launch (or most recently opened), if available.
std::string preferredSwitchAccountId();

}  // namespace kazumi
