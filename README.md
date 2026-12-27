# KazumiNX

KazumiNX is a Nintendo Switch homebrew anime browser and video player inspired by Kazumi, bringing several Animeko-style library and interaction features to a controller-and-touch friendly interface.

## Features

- Browse trending anime, seasonal schedules and search results from Bangumi.
- Five follow categories: Wish, Watching, Completed, On Hold and Dropped, plus a dedicated History view.
- Change a title's category from its detail page and sync the result with your Bangumi account.
- Bangumi personal access token authorization; account data stays on your console.
- Touch-friendly player controls: brightness and volume edge swipes, scrub preview, long-press 2x playback and touch exit. The loading OSD is a compact 134px square (60% of the previous size) with only percentage and speed; other transient OSD notices are scaled to 80%. Backward seeks show a left-pointing arrow.
- XVideos-style square buffering OSD: the whole neutral translucent square fills from the bottom with the cache-buffering percentage; the completed part is denser, and the box shows only the percentage and live transfer rate.
- Built-in interface languages: Simplified Chinese, Traditional Chinese and English, selectable in **My > Appearance** and saved on the console. Top navigation tabs, footer button hints, dialogs, keyboard prompts and player status follow the selected language immediately, independently of the console's system language.
- Anime detail titles can independently switch between Simplified Chinese, Traditional Chinese and English. English prefers available English metadata or the matched English-source title and falls back to the original title when none is available.
- A compact icon-only home rail uses Kazumi-style home, timeline, search, favorite and settings icons in square 56px tiles. The freed space is used for larger 215×346 anime cards with tighter page margins.
- Focused anime detail pages: Synopsis, Production Info, Characters & Cast and Comments sections were removed; tags, source/episode selection and Related Entries remain.
- Native English-softsub source: AnikotoTV is searched independently and only sub routes whose MegaPlay caption list contains an English track are accepted. English VTT files are downloaded, validated and cached before playback; episodes without English captions are rejected instead of silently starting without subtitles.
- Remote video-source rule management: online KazumiRules updates, SD-card import and direct URL import.
- Configurable in-memory cover cache: Off, 20, 50, 100 or 200 MB.
- Bundled license texts and third-party notices available from the About page.

## Download

Download the latest NRO and the corresponding complete source archive from [GitHub Releases](https://github.com/PhoenixKawasaki/KazumiNX/releases/latest).

## Usage

1. Copy `KazumiNX.nro` to the `switch` directory on your Switch SD card.
2. Launch it from hbmenu or Sphaira.
3. Optional: open the **My** tab and authorize a Bangumi account with a personal access token from <https://next.bgm.tv/demo/access-token>. The token is stored locally on the console.
4. Optional: manage video-source rules from **My > Video Rule Management**.
5. Optional: change the interface language from **My > Appearance > Interface language**. In English mode only the native English-softsub source is listed, keeping the source list consistent with the selected language.
6. On an anime detail page, use the title-language chips (Chinese S / Chinese T / English) to change only the title display language. This is saved and does not change the interface language.

English-source subtitles are attached automatically after a track is verified. You can turn automatic attachment off under **My > Playback & Danmaku Settings > English subtitles**. The AnikotoTV site and MegaPlay player are third-party services and may change their HTML, hosts or encryption parameters; when that happens the native adapter reports an error rather than playing an unverified source. No login, CAPTCHA bypass or DRM circumvention is implemented.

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
pwsh scripts/publish_github_release.ps1 -Version 0.16.0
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
