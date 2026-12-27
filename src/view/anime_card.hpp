#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <borealis.hpp>

#include "core/bangumi.hpp"
#include "core/ui_icons.hpp"
#include "core/ui_material.hpp"
#include "core/ui_typography.hpp"
#include "view/anime_title_label.hpp"
#include "view/icon_label.hpp"
#include "view/image_loader.hpp"
#include "view/localized_label.hpp"
#include "view/theme.hpp"
#include "view/touch.hpp"

namespace kazumi {

// Shared horizontal anime card used by the timeline/schedule, history and
// related-entry lists. Keeping one builder guarantees those surfaces have the
// same cover, title, subtitle, chevron and spacing.
inline brls::View* makeAnimeHistoryCard(
    const BangumiItem& item, const std::string& subtitle,
    std::shared_ptr<std::atomic<bool>> alive, std::function<void()> onClick) {
    auto* card = new brls::Box();
    card->setId("subject-" + std::to_string(item.id));
    card->setAxis(brls::Axis::ROW);
    card->setAlignItems(brls::AlignItems::CENTER);
    card->setHeight(material::historyCardHeight);
    card->setPadding(material::historyCardPaddingV, material::spaceLg,
                     material::historyCardPaddingV, material::spaceLg);
    card->setMarginBottom(material::spaceSm);
    card->setCornerRadius(material::switchCardRadius);
    card->setHighlightCornerRadius(material::switchCardRadius);
    card->setBackgroundColor(surfaceRaisedColor());
    card->setBorderColor(surfaceRaisedColor());
    card->setBorderThickness(1.0f);
    card->setFocusable(true);
    card->setHideHighlightBackground(true);

#ifdef KAZUMINX_ENABLE_COVERS
    auto* cover = new CoverImage();
    cover->setWidth(material::historyCoverWidth);
    cover->setHeight(material::historyCoverHeight);
    cover->setCornerRadius(material::switchCoverRadius);
    cover->setScalingType(brls::ImageScalingType::FILL);
    cover->setBackgroundColor(surfaceMutedColor());
    cover->setMarginRight(16);
    card->addView(cover);

    if (!item.coverUrl.empty()) {
        ImageLoader::instance().load(cover, item.coverUrl, std::move(alive));
    }
#else
    (void)alive;  // Covers disabled: no image lifetime token is needed.
#endif

    auto* info = new brls::Box();
    info->setAxis(brls::Axis::COLUMN);
    info->setGrow(1.0f);

    auto* title = new AnimeTitleLabel();
    title->setFontSize(material::historyTitleFontSize);
    title->setTextColor(primaryTextColor());
    title->setAnime(item);
    info->addView(title);

    auto* secondary = new LocalizedLabel();
    secondary->setFontSize(typography::kLabelMedium);
    secondary->setMarginTop(5);
    secondary->setTextColor(secondaryTextColor());
    secondary->setText(subtitle);
    info->addView(secondary);

    card->addView(info);
    auto* chevron = new IconLabel(icons::kChevronRight);
    chevron->setFontSize(26);
    chevron->setMarginLeft(12);
    chevron->setTextColor(secondaryTextColor());
    card->addView(chevron);

    if (onClick) {
        card->registerClickAction([cb = std::move(onClick)](brls::View*) {
            cb();
            return true;
        });
        enableTouchTap(card);
    }
    return card;
}

}  // namespace kazumi
