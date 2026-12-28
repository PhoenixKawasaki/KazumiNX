# KazumiNX

KazumiNX is a Nintendo Switch homebrew anime browser and video player inspired by Kazumi, bringing several Animeko-style library and interaction features to a controller-and-touch friendly interface.

## Features

- Browse trending anime, seasonal schedules and search results from Bangumi.
- Five follow categories: Wish, Watching, Completed, On Hold and Dropped, plus a dedicated History view.
- Change a title's category from its detail page and sync the result with your Bangumi account.
- Bangumi personal access token authorization; account data stays on your console.
- Switch accounts: the software uses the Switch system account selected at launch (or the most recently opened system account) and automatically maps it to one local profile in KazumiNX, using the same account key as wiliwili. There is no in-app account or profile picker. Each profile keeps its own Bangumi sign-in, favorites, history, preferred sources and search history, while appearance, player preferences and caches stay device-wide.
- Touch-friendly player controls: brightness and volume edge swipes, scrub preview, long-press 2x playback and touch exit. The loading OSD is a compact 134px square (60% of the previous size) with only percentage and speed. Its title and detail text use the same font sizes as the seek OSD popup, with more comfortable line spacing. Other transient OSD notices are scaled to 80%. Backward seeks show a left-pointing arrow.
- XVideos-style square buffering OSD: the whole neutral translucent square fills from the bottom with the cache-buffering percentage; the completed part is denser, and the box shows only the percentage and live transfer rate.
- Built-in interface languages: Simplified Chinese, Traditional Chinese and English, selectable in **My > Appearance** and saved on the console. Top navigation tabs, footer button hints, dialogs, keyboard prompts and player status follow the selected language immediately, independently of the console's system language.
- Anime titles on every cover, list and detail page follow the interface language automatically; there is no separate title-language switch. English mode resolves English aliases from Animeko metadata by Bangumi ID, caches them locally, and updates every matching cover in place. It falls back to the matched English-source title or the original title when no alias is available. Subject tags also follow the interface language; common genres and labels are translated for English, while untranslatable Chinese proper names are omitted from the English tag list.
- A compact icon-only home rail uses Kazumi-style home, timeline, search, favorite and settings icons. Each square tile is 64px with a 36px icon in an 88px rail; the freed space is used for larger 215×346 anime cards with tighter page margins.
- Focused anime detail pages: Synopsis, Production Info, Characters & Cast and Comments sections were removed; tags, source/episode selection and Related Entries remain. Related entries use the same horizontal cover cards as the seasonal timeline, and both their titles and relation labels (Sequel, Prequel, Spin-off, Related and so on) follow the interface language.
- Native English sources: AnikotoTV is searched independently for its English-softsub and English-dub routes. Only routes whose MegaPlay caption list contains an English track are accepted. English VTT files are downloaded, validated and cached before playback; episodes without English captions are rejected instead of silently starting without subtitles. English mode lists these two sources and verified subtitles attach automatically. English mode also filters danmaku to English-only entries; Chinese mode uses only Chinese-oriented rules and converts Traditional UI danmaku to Traditional Chinese.
- Remote video-source rule management: online KazumiRules updates, SD-card import and direct URL import.
- Configurable in-memory cover cache: Off, 20, 50, 100 or 200 MB.
- Bundled license texts and third-party notices available from the About page.

## Download

Download the latest NRO and the corresponding complete source archive from [GitHub Releases](https://github.com/PhoenixKawasaki/KazumiNX/releases/latest).

## Usage

1. Copy `KazumiNX.nro` to the `switch` directory on your Switch SD card.
2. Launch it from hbmenu or Sphaira.
3. Launch with the desired Switch system account selected (the software uses the launch-selected or last-opened account automatically; there is no in-app chooser). The first entry for an account automatically creates its local profile; optionally authorize that profile's Bangumi account in **My** with a personal access token from <https://next.bgm.tv/demo/access-token>. The token is stored locally in that profile on the console.
4. Optional: manage video-source rules from **My > Video Rule Management**.
5. Optional: change the interface language from **My > Appearance > Interface language**. In English mode the native AnikotoTV English-softsub and English-dub sources are listed, keeping the source list consistent with the selected language.
6. There is no separate anime-title language switch: titles follow the same interface language as the rest of the application.

For both native AnikotoTV English sources, subtitles are attached automatically after a track is verified and there is no separate subtitle-language or enable switch. The AnikotoTV site and MegaPlay player are third-party services and may change their HTML, hosts or encryption parameters; when that happens the native adapter reports an error rather than playing an unverified source. No login, CAPTCHA bypass or DRM circumvention is implemented. English danmaku currently filters the existing provider pools to English-only messages; it does not invent translations and may show no matches when no English comments are available.

Network availability depends on your region and provider. ECH is the default loading route on networks where direct connections are blocked; direct and mirror routes remain selectable.

## Build

Builds are performed with devkitPro/devkitA64 and the project toolchain. See the scripts under `scripts/` for the expected environment.

```bash
bash scripts/build_host.sh              # host unit tests
bash scripts/build_switch.sh            # release NRO
bash scripts/build_switch.sh --fixtures # offline UI fixture NRO
bash scripts/build_switch.sh --replay   # real-network replay NRO
```

The release NRO is written to `build-switch/KazumiNX.nro`.

### Publishing a binary release update

With GitHub credentials available to Git Credential Manager:

```powershell
pwsh scripts/publish_github_release.ps1 -Version 0.17.0
```

The script uploads or replaces only **KazumiNX.nro** (no version number in the asset filename) on the release. It does not submit source files or upload a locally built source archive. GitHub automatically generates the **Source code (zip)** and **Source code (tar.gz)** archives from the release tag. Keep the tagged commit in sync with the source you want GitHub to archive. The repository README is maintained in English.

## Project layout

- `src/` — application source code (C++/Borealis)
- `third_party/borealis/` — adapted Borealis UI framework
- `tests/` — host tests and UI replay scenarios
- `scripts/` — build, test, deployment and release-publishing scripts
- `docs/` — version and design notes

## Credits

- Source project: Kazumi — <https://github.com/Predidit/Kazumi>
- Reference project: Animeko — <https://github.com/open-ani/ani>
- Reference project: wiliwili — <https://github.com/xfangfang/wiliwili>
- English source reference: AnikotoTV/MegaPlay public endpoints (implementation informed by the open-source RECONSUMET.TS extractor).
- KazumiNX contributors / Animeko contributors / PhoenixKawasaki

Third-party components retain their own licenses; full texts are included with the application and source distribution.

## License

GPL-3.0. See [LICENSE](LICENSE).
