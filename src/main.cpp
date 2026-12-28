#include <borealis.hpp>
#include <curl/curl.h>
#if defined(__SWITCH__)
#include <sys/stat.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <exception>
#include <fstream>
#include <string>
#include <vector>

#include "core/bangumi.hpp"
#include "core/danmaku_text.hpp"
#include "core/image_accel.hpp"
#include "core/i18n.hpp"
#include "core/store.hpp"
#include "core/switch_accounts.hpp"
#include "core/worker.hpp"
#include "pages/detail_activity.hpp"
#include "pages/emoji_preview_activity.hpp"
#include "pages/main_activity.hpp"
#include "pages/player_activity.hpp"
#include "view/color_emoji_atlas.hpp"
#include "view/image_loader.hpp"
#include "view/mpv_core.hpp"
#include "view/startup_notices.hpp"
#include "view/theme.hpp"

#ifdef KAZUMINX_UI_TEST
void replayFrame();
#endif

namespace {

FILE* gLog = nullptr;

void onTerminate() {
    if (gLog) {
        std::fprintf(gLog, "[KazumiNX] !!! std::terminate\n");
        if (auto err = std::current_exception()) {
            try {
                std::rethrow_exception(err);
            } catch (const std::exception& ex) {
                std::fprintf(gLog, "[KazumiNX] !!! exception: %s\n", ex.what());
            } catch (...) {
                std::fprintf(gLog, "[KazumiNX] !!! unknown exception\n");
            }
        }
        std::fflush(gLog);
    }
    std::abort();
}

}  // namespace

int main(int /*argc*/, char* /*argv*/[]) {
#if defined(__SWITCH__)
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/KazumiNX", 0777);
    gLog = std::fopen("sdmc:/switch/KazumiNX/last-run.log", "w");
    if (gLog) {
        std::setvbuf(gLog, nullptr, _IOLBF, 0);
        brls::Logger::setLogOutput(gLog);
    }
#endif
    std::set_terminate(onTerminate);
    brls::Logger::setLogLevel(brls::LogLevel::LOG_DEBUG);
    brls::Logger::info("[KazumiNX] start");

    curl_global_init(CURL_GLOBAL_DEFAULT);
    // Device-wide settings and the profile index are safe to load before the
    // window exists. Account/profile data is loaded automatically for the
    // Switch account selected at launch (or the fallback/default profile).
    kazumi::LocalStore::instance().loadSettings();
    kazumi::setUiLanguage(
        kazumi::uiLanguageFromCode(kazumi::LocalStore::instance().uiLanguageCode()));
    kazumi::ImageLoader::instance().setCacheCapacityMb(
        kazumi::LocalStore::instance().coverCacheSizeMb());
    kazumi::MpvCore::instance().setCacheBudgetMb(
        kazumi::LocalStore::instance().coverCacheSizeMb());

    if (!brls::Application::init()) {
        brls::Logger::error("Unable to init borealis application");
        curl_global_cleanup();
        return EXIT_FAILURE;
    }
    // Application::init() loads the console/system locale. Override it with
    // the saved in-app language so framework hints and dialogs follow the same
    // language as the rest of the interface from the first frame.
    brls::loadTranslationsForLocale(kazumi::uiLanguageBorealisLocale(kazumi::uiLanguage()));
    brls::Application::getPlatform()->exitToHomeMode(true);
    brls::Application::createWindow("KazumiNX");
    brls::Logger::info("[KazumiNX] window created");

    const bool iconFontLoaded = brls::Application::loadFontFromFile(
        "MaterialIcons", "romfs:/material/MaterialIcons-Regular.ttf");
    brls::Logger::info("Material Icons font loaded={}", iconFontLoaded ? 1 : 0);

    // Optional monochrome emoji fallback (Noto Emoji Bold, OFL-1.1, bundled
    // from wiliwili's resources/font/emoji.ttf). The Switch loader's optional
    // USER_EMOJI_PATH hook is empty by default, and the desktop loader only
    // attaches an emoji fallback to FONT_REGULAR rather than the Chinese font
    // explicitly used by the danmaku overlay. Register both here so Switch and
    // Eden share the same per-code-point fallback path.
    bool emojiFontLoaded = brls::Application::loadFontFromFile(
        brls::FONT_EMOJI, "romfs:/font/emoji.ttf");
    if (emojiFontLoaded) {
        const int emojiFontId = brls::Application::getFont(brls::FONT_EMOJI);
        const int chineseId = brls::Application::getFont(brls::FONT_CHINESE_SIMPLIFIED);
        const int regularId = brls::Application::getFont(brls::FONT_REGULAR);
        const int defaultId = brls::Application::getDefaultFont();
        NVGcontext* vg = brls::Application::getNVGContext();
        if (emojiFontId == brls::FONT_INVALID || !vg) {
            emojiFontLoaded = false;
        } else {
            for (const int baseId : {chineseId, regularId, defaultId}) {
                if (baseId != brls::FONT_INVALID && baseId != emojiFontId) {
                    nvgAddFallbackFontId(vg, baseId, emojiFontId);
                }
            }
            kazumi::setDanmakuEmojiFontAvailable(true);
        }
    }
    brls::Logger::info("Emoji font loaded={}", emojiFontLoaded ? 1 : 0);

    // Full-color emoji sprite atlas for danmaku (Noto Color Emoji v2.055 SVG
    // glyphs rasterized to 48px RGBA; OFL-1.1). Failure is non-fatal: text
    // falls back to monochrome Noto Emoji / sanitizer as before.
    const bool colorEmojiLoaded =
        kazumi::ColorEmojiAtlas::instance().load(brls::Application::getNVGContext());
    if (colorEmojiLoaded) kazumi::setDanmakuColorEmojiAvailable(true);
    brls::Logger::info("Color emoji atlas loaded={}", colorEmojiLoaded ? 1 : 0);

    kazumi::loadThemePreference();
    kazumi::loadImageAccelerationPreference();
    brls::Logger::info("[KazumiNX] image acceleration: {}", kazumi::imageAccelerationName());

    // Resolve the Switch account before MainActivity: MainActivity snapshots
    // the active account into its sync worker and must never see a profile
    // change during its lifetime. There is no in-app account/profile picker:
    // the account selected by the Switch system at launch (falling back to the
    // most recently opened system user) decides the profile automatically.
    // Read the launch-preselected account before any other account-service
    // initialization; some systems only expose it during the first init.
    const std::string preferredAccount = kazumi::preferredSwitchAccountId();
    const auto switchAccounts = kazumi::listSwitchAccounts();
    if (!switchAccounts.empty()) {
        const std::string& preferred = preferredAccount;
        std::vector<kazumi::ProfileEntry> bindings;
        bindings.reserve(switchAccounts.size());
        for (const auto& account : switchAccounts) {
            bindings.push_back(kazumi::ProfileEntry{account.id, account.nickname});
        }
        kazumi::LocalStore::instance().migrateLegacyProfilesToSystemAccounts(bindings, preferred);
        const kazumi::SwitchLocalAccount* chosen = nullptr;
        for (const auto& account : switchAccounts) {
            if (account.id == preferred) {
                chosen = &account;
                break;
            }
        }
        if (!chosen) chosen = &switchAccounts.front();
        kazumi::LocalStore::instance().activateSystemProfile(chosen->id, chosen->nickname);
        brls::Application::pushActivity(new kazumi::MainActivity());
        brls::Logger::info("[KazumiNX] MainActivity pushed for Switch account profile={} selectedBySystem={}",
                           chosen->id, preferred == chosen->id ? 1 : 0);
    } else {
        const std::string lastUsed = kazumi::LocalStore::instance().lastUsedProfileId();
        std::string selected = "default";
        const auto entries = kazumi::LocalStore::instance().profiles();
        if (std::any_of(entries.begin(), entries.end(),
                        [&lastUsed](const kazumi::ProfileEntry& entry) {
                            return entry.id == lastUsed;
                        })) {
            selected = lastUsed;
        } else if (!entries.empty()) {
            selected = entries.front().id;
        }
        kazumi::LocalStore::instance().activateSystemProfile(selected, "");
        brls::Application::pushActivity(new kazumi::MainActivity());
        brls::Logger::info("[KazumiNX] MainActivity pushed without Switch account services profile={}",
                           selected);
    }
    kazumi::showStartupNotices();

#if defined(KAZUMINX_UI_TEST) && defined(KAZUMINX_FIXTURES)
    bool emojiLabMode = false;
    bool osdLabMode = false;
    {
        std::ifstream emojiLabFile("sdmc:/switch/KazumiNX/start_emoji_lab.txt");
        if (emojiLabFile.good()) {
            emojiLabMode = true;
            std::string labMode;
            std::getline(emojiLabFile, labMode);
            if (labMode.find("danmaku") != std::string::npos)
                brls::Application::pushActivity(new kazumi::DanmakuEmojiPreviewActivity());
            else
                brls::Application::pushActivity(new kazumi::EmojiPreviewActivity());
            brls::Logger::info("[EmojiLab] opening global Label preview (replay paused)");
        }
    }
    {
        // Deterministic fixture-only OSD lab: replay paused, real mpv plays the
        // bundled SD sample so loading speed, seek feedback and thumb geometry
        // can be inspected/screenshotted without touching production startup.
        std::ifstream osdLabFile("sdmc:/switch/KazumiNX/start_player_lab.txt");
        if (osdLabFile.good()) {
            osdLabMode = true;
            std::string labUrl;
            std::getline(osdLabFile, labUrl);
            while (!labUrl.empty() && (labUrl.back() == '\r' || labUrl.back() == '\n'))
                labUrl.pop_back();
            kazumi::PlayRequest req;
            req.title = "小N播放器 · OSD 验证";
            req.url = labUrl.empty() ? "sdmc:/switch/KazumiNX/sintel.mp4" : labUrl;
            req.bgmSubjectId = 0;
            req.episode = 1;
            brls::Application::pushActivity(new kazumi::PlayerActivity(std::move(req)));
            brls::Logger::info("[OsdLab] opening real mpv playback (replay paused)");
        }
    }
#endif

#if defined(__SWITCH__)
    {
        std::ifstream detailFile("sdmc:/switch/KazumiNX/start_detail.txt");
        std::string titleLine;
        if (detailFile.is_open() && std::getline(detailFile, titleLine)) {
            while (!titleLine.empty() && (titleLine.back() == '\r' || titleLine.back() == '\n')) {
                titleLine.pop_back();
            }
            if (!titleLine.empty()) {
                kazumi::BangumiItem item;
                item.id = 400602;
                item.nameCn = titleLine;
                item.ratingScore = 8.6;
                item.rank = 15;
                item.airDate = "2023-09-29";
                brls::Application::pushActivity(new kazumi::DetailActivity(std::move(item)));
            }
        }
    }
#endif

    while (brls::Application::mainLoop()) {
#ifdef KAZUMINX_UI_TEST
#ifdef KAZUMINX_FIXTURES
        if (!emojiLabMode && !osdLabMode) replayFrame();
#else
        replayFrame();
#endif
#endif
    }

    kazumi::ImageLoader::instance().shutdown();
    kazumi::TaskWorker::instance().shutdown();
    kazumi::MpvCore::instance().shutdown();
    curl_global_cleanup();
    if (gLog) std::fclose(gLog);
    return EXIT_SUCCESS;
}
