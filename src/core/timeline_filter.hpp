#pragma once

#include <algorithm>
#include <vector>

#include "core/bangumi.hpp"

namespace kazumi {

// Kazumi timeline's "only followed" mode. Bangumi IDs are the stable identity;
// calendar entries are copies from the API and never carry the followed flag.
inline std::vector<BangumiItem> filterTimelineItems(
    const std::vector<BangumiItem>& items, bool favoritesOnly,
    const std::vector<BangumiItem>& favorites) {
    if (!favoritesOnly) return items;
    std::vector<BangumiItem> out;
    for (const auto& item : items) {
        const bool followed = std::any_of(
            favorites.begin(), favorites.end(),
            [&item](const BangumiItem& fav) { return fav.id == item.id; });
        if (followed) out.push_back(item);
    }
    return out;
}

}  // namespace kazumi
