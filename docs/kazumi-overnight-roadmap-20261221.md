# KazumiNX overnight autonomous roadmap — 2026-12-21 23:25 → 2026-12-22 07:00

Direction (latest user priority): Kazumi information architecture/content details, rendered with Windows 8/10 Metro sharp flat tiles; retain Switch default light/dark colors and all existing interaction logic. Continue unfinished functional ports after visual redesign. Make decisions autonomously, keep final package deployable and verified.

## North star / non-negotiables

- Never introduce a custom accent selector or overwrite `brls/accent` with non-Switch seed. Switch default light accent `rgb(49,79,235)` + default dark accent `rgb(0,255,204)` only. OLED/light/dark/system remain.
- Existing control IDs, start pages, D-pad graphs, default focus, LB/RB tab behavior, touch taps/drags and saved data must survive. Never break real fixture 77 PASS baseline; adding PASS cases OK.
- Avoid rounded Material shapes in our own UI: cards/chips/buttons square; only natural mascot avatar/handle remains round. No elevation/gradient treatment on tiles. Flat fills + subtle focus outline only.
- Maintain legibility over ultra-tight density: title~19/body help15/readable tokens body16 label15 small14; local log body14. Validate light and dark screenshots.

## Status completed in first pass

- [x] Remove accent selector/state/presets/file; use Borealis defaults; tests updated.
- [x] Zero card/chip/action/header/detail radii; remove outlines on filled tiles; raised surfaces for card contrast.
- [x] Sidebar Metro tiles (Borealis sidebar.cpp): neutral inactive rect, active accent rect, square focus outline, readable label.
- [x] Typography enlarged; C1 3×3 remains readable with new spacing.
- [x] 77 PASS fixture final; Light/Dark/Search/Profile real Eden captures archived in `docs/metro-refactor-20261221/`.

## Next autonomous work queue (pick highest impact, keep each increment buildable)

### UX consistency / visual QA
1. Capture Detail page Light + Dark after Metro token change; inspect header, cover square, favorite button, chips/containers, fonts, contrast. Fix any round leftovers/overflow. If real network detail fails, use fixture `start_detail` or existing screenshot hooks. Don't alter network parsing.
2. Capture Player settings, log page, dialogs, player OSD under final Metro style. Native Borealis Switch prompts may remain platform-shaped; our own overlays should be square. Check progress bar square and Little-N handle still clear. Fix overflow from bigger fonts.
3. Review sidebar light contrast: inactive white tiles on #EBEBEB could be subtle; active accent tile verified. Possibly add stronger side-rail neutral contrast but keep flat/no border. Do not lower readability.
4. Remove stale log/comment wording “Material You” where it claims old radii; already startup logger updated. Comments in ui_typography/ui_design docs can be annotated.

### Functional parity increments from `docs/kazumi-uiux-gap.md`
Prioritize small/medium, testable, content-first items that fit Metro tiles:
5. **Kazumi popular back-to-top affordance**: upstream has FAB arrow_up. Current R3 back-to-top exists only controller. Add visible/touchable square up tile (preserve R3), appears only after scroll? If callbacks hard, alternative footer button near Load more could hurt spacing. Prefer absolute overlay but verify it doesn't steal focus/taps. Could defer if risk high.
6. **Detail cross-links**: make Related entries cards clickable to push DetailActivity(item); ensure data model/BangumiItem copy lifetime safe. Characters maybe related to person page not implemented; don't fake.
7. **Timeline watch-only filter**: upstream timeline has “only follow” filter. Add a square filter chip (“全部/只看追番”) derived from LocalStore favorites, apply to day lists; keep 7-day tabs and default/focus IDs stable. Add tests/log.
8. **Search improvements**: image search/arbitrary multi-label bottom sheet are larger. A smaller safe increment could be recent keyword removal or empty/error retry tile/card consistent with Metro. Don't regress 9-filter direct states.
9. **Player**: subtitle/audio track availability via mpv properties maybe complex; simpler double-tap seek or visible select episode? Only if prior tasks clean.

### Higher-risk feature ports (only with enough time/tests)
10. Downloads/cache queue: requires storage design and disk space safety; don't ship unfinished destructive writes.
11. Rule editor/store, account/proxy settings: avoid secrets/network regressions without physical verification.
12. Comment posting/rating: auth/write side effects; not suitable autonomous unattended -> leave documented.

## Process per increment

- Inspect reference code under `reference/Kazumi` for intent; adapt to Borealis 1280×720 + Switch remote, not copy Flutter widgets literally.
- Edit via apply_patch, read before edit. Preserve submodule dirty emoji work.
- Run `scripts/build_host.sh`.
- Build fixtures and run `scripts/test_eden.ps1 -Package build-switch/KazumiNX-fixtures.nro ...` full after UI structural/token changes; at least targeted GUI smoke for tiny visual-only.
- If using real Eden GUI: stop existing, back up AppData files, don't leave start markers, kill test servers/Eden, restore AppData and release package. CUA window background screenshots avoid stealing focus. `scripts/test_eden.ps1` restores baseline.
- Always end with `build_switch.sh`, `--fixtures`, `--replay`: verify artifact hashes and ensure final `KazumiNX.nro` is release not fixture. MTP may appear; if connected can deploy and readback SHA then ask human for on-device actions; MTP only doesn't grant input.
- Update docs changelog + gap list, archive key screenshots only. Final when deadline or truly blocked: report done / not done honestly.
