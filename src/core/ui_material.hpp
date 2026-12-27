#pragma once

namespace kazumi {
namespace material {

// Layout tokens for the Kazumi content structure rendered in a Windows
// 8/10 Metro tile language: sharp rectangles, flat fills, Switch colours.
constexpr float spaceXs = 4.0f;
constexpr float spaceSm = 8.0f;
constexpr float spaceMd = 12.0f;
constexpr float spaceLg = 16.0f;
constexpr float spaceXl = 24.0f;
constexpr float spaceXxl = 32.0f;

constexpr float shapeExtraLarge = 28.0f;
constexpr float shapeLarge = 24.0f;
constexpr float shapeMedium = 16.0f;
constexpr float shapeSmall = 12.0f;

// Metro tile geometry: flat sharp-cornered rectangles. Large hit areas remain.
constexpr float switchCardRadius = 0.0f;
constexpr float switchLogRowRadius = 0.0f;
constexpr float switchCoverRadius = 0.0f;

// Compact option/settings rows adopted 2026-12-21 after real Eden comparison.
// Whole-row settings cards stay full width but use tighter padding and type.
constexpr float rowPaddingV = 10.0f;
constexpr float rowPaddingH = 16.0f;
constexpr float rowMarginBottom = 8.0f;
constexpr float rowTitleFontSize = 19.0f;
constexpr float rowSubtitleFontSize = 15.0f;
constexpr float rowSubtitleGap = 3.0f;
constexpr float rowChevronFontSize = 24.0f;

// Search C1: three rows of three compact filter cards. The type sizes stay at
// the row spec above; only vertical rhythm and column count become denser.
constexpr float filterCardPaddingV = 9.0f;
constexpr float filterCardPaddingH = 16.0f;
constexpr float filterCardGapX = 8.0f;
constexpr float filterCardGapY = 8.0f;
constexpr float filterChevronGap = 6.0f;
constexpr float filterChevronFontSize = 18.0f;

// Explicit icon pills. Refresh stays right-aligned in the title row; trending
// load-more uses the same box size below the poster grid.
constexpr float headerActionWidth = 104.0f;
constexpr float headerActionHeight = 34.0f;
constexpr float headerActionRadius = 0.0f;
constexpr float headerActionFontSize = 16.0f;
constexpr float headerActionIconFontSize = 17.0f;
constexpr float headerActionIconGap = 4.0f;
constexpr float headerActionSpacing = 8.0f;

// Small option chips (weekdays/history/hot words/trending tags). The larger
// action pills on the detail page (A4) deliberately keep their old sizing.
constexpr float chipPaddingV = 7.0f;
constexpr float chipPaddingH = 14.0f;
constexpr float chipMarginRight = 8.0f;
constexpr float chipMarginBottom = 6.0f;
constexpr float chipRadius = 0.0f;
constexpr float optionChipFontSize = 15.0f;
constexpr float iconChipPaddingH = 12.0f;

// Card trash controls are slim neutral side rails matching the full height of
// the clickable card to their left; only the glyph is scaled 22 -> 33px (1.5x).
constexpr float cardDeleteWidth = 56.0f;
// Kazumi icon-rail wave: the text sidebar (224px) became an 80px icon rail,
// so the freed width goes to larger cards. Row width = 5 * (215 + 12 margin)
// = 1135px, within 1160px content width (1280 - 80 sidebar - 40 padding).
constexpr float posterCardWidth = 215.0f;       // 1.144x prior 187.92
constexpr float posterCardHeight = 346.0f;      // same aspect ratio
constexpr float posterCoverWidth = 190.0f;      // preserves 0.751 poster ratio
constexpr float posterCoverHeight = 253.0f;
constexpr float posterTitleFontSize = 20.0f;    // slightly larger than 18.4
constexpr float posterRatingFontSize = 17.5f;
// Timeline/history landscape rows: slimmer rail, larger poster thumbnail.
constexpr float historyCardHeight = 124.0f;
constexpr float historyCoverWidth = 80.0f;
constexpr float historyCoverHeight = 112.0f;
constexpr float historyCardPaddingV = 4.0f;
constexpr float historyTitleFontSize = 21.85f;  // 19 * 1.15
constexpr float deleteIconSize = 33.0f;

// A4 exception: standalone action pills ("重新搜索"/"加载更多评论") stay large
// for visibility/focus. Do not couple them to the compact option-chip tokens.
constexpr float actionChipPaddingV = 10.0f;
constexpr float actionChipPaddingH = 18.0f;
constexpr float actionChipMarginRight = 10.0f;
constexpr float actionChipMarginBottom = 8.0f;
constexpr float actionChipRadius = 0.0f;
constexpr float actionChipFontSize = 17.0f;
}  // namespace material
}  // namespace kazumi
