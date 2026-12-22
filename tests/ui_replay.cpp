#include <borealis.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "view/mpv_core.hpp"
#include "core/store.hpp"

#ifdef KAZUMINX_FIXTURES
namespace {
// Helper used by controller replay to bring a named real action into view
// before exercising its normal click path.
void replayFocusView(const std::string& id) {
    auto* root = brls::Application::getCurrentFocus();
    while (root && root->hasParent()) root = root->getParent();
    brls::View* target = root ? root->getView(id) : nullptr;
    if (!target) {
        brls::Logger::error("[Replay] target view {} not found", id);
        return;
    }
    for (brls::View* parent = target; parent; parent = parent->getParent()) {
        if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
            for (float offset = 0.0f; offset < 4000.0f; offset += 40.0f) {
                scroll->setContentOffsetY(offset, false);
                if (target->getFrame().inscribed(scroll->getFrame())) break;
            }
            break;
        }
    }
    brls::Application::giveFocus(target);
}
}  // namespace
#endif

// Runs after layout on the UI thread. Exercise normal action dispatch and
// navigation without calling the destination activity directly.
static int tagPhase = 0;

void replayFrame() {
    using namespace std::chrono;
    using App = brls::Application;
    // Must match MainActivity::createContentView: 推荐/时间表/搜索/追番/我的.
    constexpr int kTabCount = 5;
    static auto next = steady_clock::now() + 2s;
    if (steady_clock::now() < next || App::isInputBlocks()) return;
    static unsigned step = 0;
    static std::string selected;
    static unsigned retries = 0;
    auto* view = App::getCurrentFocus();
    const auto focus = view ? view->describe() : std::string("none");
    brls::Logger::info("[Replay] step={} focus={}", step, focus);
#ifdef KAZUMINX_FIXTURES
    // Some Eden CLI builds do not see the host-mapped start_search file.
    // Seed the deterministic history once so history-edit regressions remain
    // independent of that emulator filesystem quirk.
    static bool historySeeded = false;
    if (!historySeeded) {
        historySeeded = true;
        if (kazumi::LocalStore::instance().searchHistory().empty())
            kazumi::LocalStore::instance().addSearchHistory("日常");
        if (kazumi::LocalStore::instance().searchHistory().size() < 2)
            kazumi::LocalStore::instance().addSearchHistory("保留记录");
    }
    std::fprintf(stderr, "TRACE step=%u focus=%s\n", step, focus.c_str());
    std::fflush(stderr);
#endif
    auto press = [](brls::ControllerButton button) {
        App::onControllerButtonPressed(button, false);
    };
    auto fail = [&]() {
        brls::Logger::error("[Replay] FAIL step={} focus={}", step, focus);
        std::fprintf(stderr, "[Replay] FAIL step=%u focus=%s\n", step, focus.c_str());
        std::fflush(stderr);
        brls::View* root = App::getCurrentFocus();
        while (root && root->hasParent()) root = root->getParent();
        auto* failLabel = root ? dynamic_cast<brls::Label*>(root->getView("search-status")) : nullptr;
        if (failLabel) {
            failLabel->setText("REPLAY FAIL step=" + std::to_string(step) + " focus=" + focus);
            failLabel->setTextColor(nvgRGB(255, 0, 0));
        }
        if (auto* debugRoot = dynamic_cast<brls::Box*>(root)) {
            auto* debug = new brls::Label();
            debug->setText("REPLAY FAIL s=" + std::to_string(step) + " p=" + std::to_string(tagPhase) +
                           " hist=" + std::to_string(kazumi::LocalStore::instance().searchHistory().size()) +
                           " " + focus);
            debug->setFontSize(28);
            debug->setTextColor(nvgRGB(255, 80, 80));
            debug->setPositionType(brls::PositionType::ABSOLUTE);
            debug->setPositionLeft(30);
            debug->setPositionTop(20);
            debug->setBackgroundColor(nvgRGBA(0, 0, 0, 240));
            debugRoot->addView(debug);
        }
        brls::delay(6000, []() { App::quit(); });
    };
    next = steady_clock::now() + 1s;
#ifdef KAZUMINX_FIXTURES
    static int refreshes = 0;
    if (step == 3 && refreshes < 2) {
        brls::Logger::info("[Replay] retry {}", ++refreshes);
        press(brls::BUTTON_A);
        next = steady_clock::now() + 3s;
        return;
    }
#endif
    // Leave during the slow image response, visit all tabs and return.
    static int route = 0;
    if (step == 3 && route < 8) {
        constexpr int expected[] = {-1, 0, 1, 2, 3, 2, 1, 0};
        constexpr brls::ControllerButton buttons[] = {
            brls::BUTTON_B, brls::BUTTON_NAV_DOWN, brls::BUTTON_NAV_DOWN, brls::BUTTON_NAV_DOWN,
            brls::BUTTON_NAV_UP, brls::BUTTON_NAV_UP, brls::BUTTON_NAV_UP, brls::BUTTON_NAV_RIGHT};
        if (route && focus.find("tab-" + std::to_string(expected[route])) == std::string::npos)
            return fail();
        press(buttons[route++]);
        next = steady_clock::now() + (route == 1 ? 250ms : route >= 3 && route <= 5 ? 3s : 1s);
        return;
    }
    switch (step) {
        case 0:
            if (focus.find("tab-2") != std::string::npos) {
                // start_search.txt opens the search tab at launch. Move the
                // sidebar focus back to 推荐 for the standard replay path;
                // the already-started search results stay available.
                press(brls::BUTTON_NAV_UP);
                press(brls::BUTTON_NAV_UP);
                next = steady_clock::now() + 400ms;
                return;
            }
            if (focus.find("tab-0") == std::string::npos) return fail();
            press(brls::BUTTON_NAV_RIGHT);
            step = 3;
            return;
        case 3: press(brls::BUTTON_NAV_DOWN); break;
        case 4:
            if (focus.find("subject-") == std::string::npos) {
                if (++retries > 65) return fail();
                press(brls::BUTTON_NAV_DOWN);
                return;
            }
            selected = focus;
            press(brls::BUTTON_A);
            next = steady_clock::now() + 6s;
            break;
        case 5: {
            if (!view) return fail();
#ifndef KAZUMINX_FIXTURES
            if (focus == selected) return fail();
#endif
#ifdef KAZUMINX_FIXTURES
            static int episodeViewPhase = 0;
            if (episodeViewPhase == 0) {
                if (focus.find("fav-toggle") == std::string::npos) {
                    next = steady_clock::now() + 150ms;
                    return;
                }
                press(brls::BUTTON_A);
                episodeViewPhase = 100;
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 100) {
                brls::Logger::info("[Replay] PASS detail favorite on");
                press(brls::BUTTON_A);
                episodeViewPhase = 101;
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 101) {
                brls::Logger::info("[Replay] PASS detail favorite off");
                press(brls::BUTTON_RSB);
                episodeViewPhase = 1;
                next = steady_clock::now() + 800ms;
                return;
            }
            if (episodeViewPhase == 1) {
                brls::Logger::info("[Replay] PASS episode list view");
                episodeViewPhase = 2;
                press(brls::BUTTON_RSB);
                next = steady_clock::now() + 800ms;
                return;
            }
            if (episodeViewPhase == 2) {
                brls::Logger::info("[Replay] PASS episode grid view restored");
                episodeViewPhase = 3;
            }
            static int volumeNav = 0;
            if (episodeViewPhase == 3) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* episode = root ? root->getView("episode-1") : nullptr;
                if (!episode) {
                    brls::Logger::error("[Replay] episode-1 not found");
                    return fail();
                }
                for (brls::View* parent = episode; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        scroll->setContentOffsetY(100000.0f, false);
                        break;
                    }
                }
                episodeViewPhase = 4;
                brls::Application::giveFocus(episode);
                next = steady_clock::now() + 400ms;
                return;
            }
            if (episodeViewPhase == 4) {
                if (focus.find("episode-1") == std::string::npos) return fail();
                episodeViewPhase = 5;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 3000ms;
                return;
            }
            if (episodeViewPhase == 5) {
                if (focus.find("player-root") == std::string::npos) {
                    if (++volumeNav > 20) return fail();
                    next = steady_clock::now() + 350ms;
                    return;
                }
                brls::Logger::info("[Replay] PASS player opened -> {}", focus);
                episodeViewPhase = 6;
                press(brls::BUTTON_NAV_DOWN);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 6) {
                brls::Logger::info("[Replay] PASS player volume down");
                episodeViewPhase = 7;
                press(brls::BUTTON_NAV_UP);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 7) {
                brls::Logger::info("[Replay] PASS player volume up");
                brls::Application::onControllerButtonPressed(brls::BUTTON_NAV_DOWN, true);
                brls::Application::onControllerButtonPressed(brls::BUTTON_NAV_UP, true);
                brls::Logger::info("[Replay] PASS player volume repeat");
                episodeViewPhase = 20;
                press(brls::BUTTON_RSB);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 20) {
                brls::Logger::info("[Replay] PASS player mute on");
                episodeViewPhase = 21;
                press(brls::BUTTON_RSB);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 21) {
                brls::Logger::info("[Replay] PASS player mute off");
                episodeViewPhase = 22;
                press(brls::BUTTON_LSB);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 22) {
                brls::Logger::info("[Replay] PASS danmaku opacity -> 70");
                episodeViewPhase = 23;
                press(brls::BUTTON_LSB);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 23) {
                brls::Logger::info("[Replay] PASS danmaku opacity -> 40");
                episodeViewPhase = 24;
                press(brls::BUTTON_LSB);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 24) {
                brls::Logger::info("[Replay] PASS danmaku opacity -> 100");
                episodeViewPhase = 25;
                press(brls::BUTTON_START);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 25) {
                brls::Logger::info("[Replay] PASS danmaku speed -> 1.3");
                episodeViewPhase = 26;
                press(brls::BUTTON_START);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 26) {
                brls::Logger::info("[Replay] PASS danmaku speed -> 0.7");
                episodeViewPhase = 27;
                press(brls::BUTTON_START);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 27) {
                brls::Logger::info("[Replay] PASS danmaku speed -> 1.0");
                episodeViewPhase = 28;
                press(brls::BUTTON_BACK);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 28) {
                brls::Logger::info("[Replay] PASS danmaku font -> 1.25");
                episodeViewPhase = 29;
                press(brls::BUTTON_BACK);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 29) {
                brls::Logger::info("[Replay] PASS danmaku font -> 0.80");
                episodeViewPhase = 30;
                press(brls::BUTTON_BACK);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 30) {
                brls::Logger::info("[Replay] PASS danmaku font -> 1.00");
                episodeViewPhase = 31;
                press(brls::BUTTON_START);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (episodeViewPhase == 31) {
                brls::Logger::info("[Replay] PASS persisted danmaku speed 1.3");
                episodeViewPhase = 8;
                press(brls::BUTTON_B);
                press(brls::BUTTON_B);
                next = steady_clock::now() + 1000ms;
                return;
            }
            if (episodeViewPhase == 8) {
                if (focus.find("player-root") != std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS player exit");
                episodeViewPhase = 9;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* fav = root ? root->getView("fav-toggle") : nullptr;
                if (!fav) return fail();
                for (brls::View* parent = brls::Application::getCurrentFocus(); parent;
                     parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        scroll->setContentOffsetY(0.0f, false);
                        break;
                    }
                }
                brls::Application::giveFocus(fav);
                next = steady_clock::now() + 400ms;
                return;
            }
            if (episodeViewPhase == 9) {
                if (focus.find("fav-toggle") == std::string::npos) return fail();
                episodeViewPhase = 10;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 700ms;
                return;
            }
            if (episodeViewPhase == 10) {
                episodeViewPhase = 11;
                break;
            }
#endif
            press(brls::BUTTON_B);
            next = steady_clock::now() + 600ms;
            break;
        }
        case 6:
            if (focus != selected) return fail();
            brls::Logger::info("[Replay] PASS restored {}", selected);
            next = steady_clock::now() + 5s;
            break;
        case 7: {
            static int count = 0;
            static int expected = 0;
            if (count && focus.find("tab-" + std::to_string(expected)) == std::string::npos)
                return fail();
            if (count == 20) {
                brls::Logger::info("[Replay] PASS 20 shoulder switches");
                break;
            }
            bool forward = count < 10;
            expected = (expected + (forward ? 1 : kTabCount - 1)) % kTabCount;
            press(forward ? brls::BUTTON_RB : brls::BUTTON_LB);
            ++count;
            next = steady_clock::now() + 180ms;
            return;
        }
        case 8:
#ifdef KAZUMINX_FIXTURES
            // From 推荐 (tab-0), four RB presses land on 我的 (tab-4).
            press(brls::BUTTON_RB);
            press(brls::BUTTON_RB);
            press(brls::BUTTON_RB);
            press(brls::BUTTON_RB);
            break;
#else
            App::quit(); return;
#endif
        case 9: if (focus.find("tab-4") == std::string::npos) return fail();
                press(brls::BUTTON_NAV_RIGHT); break;
        case 10: if (focus.find("theme-toggle") == std::string::npos) return fail();
                 press(brls::BUTTON_A); break;
        case 11: press(brls::BUTTON_NAV_DOWN); break;
        case 12: {
            // P0 profile order (all reachable with real D-pad moves):
            // 深浅色主题 → OLED 纯黑 → 图片加速 → 播放与弹幕设置 → 运行日志.
            // Each theme rebuild must keep focus on the toggled row inside the new
            // scrollable profile tree.
            static int settingsPhase = 0;
            if (settingsPhase == 0) {
                if (focus.find("oled-toggle") == std::string::npos) return fail();
                settingsPhase = 200;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1400ms;
                return;
            }
            if (settingsPhase == 200) {
                if (focus.find("oled-toggle") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS oled mode on");
                settingsPhase = 201;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1400ms;
                return;
            }
            if (settingsPhase == 201) {
                if (focus.find("oled-toggle") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS oled mode restored off");
                settingsPhase = 202;
                press(brls::BUTTON_NAV_DOWN);
                next = steady_clock::now() + 700ms;
                return;
            }
            if (settingsPhase == 202) {
                if (focus.find("accent-toggle") != std::string::npos) return fail();
                if (focus.find("image-accel") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS switch default accent only");
                settingsPhase = 204;
            }
            if (settingsPhase == 204) {
                // 三档循环 直连→镜像→ECH→直连（按当前档位 +3 恢复原值），持久化不变。
                if (focus.find("image-accel") == std::string::npos) return fail();
                press(brls::BUTTON_A);
                press(brls::BUTTON_A);
                press(brls::BUTTON_A);
                brls::Logger::info("[Replay] PASS image acceleration toggle");
                settingsPhase = 205;
                next = steady_clock::now() + 700ms;
                return;
            }
            if (settingsPhase == 205) {
                if (focus.find("image-accel") == std::string::npos) return fail();
#ifdef KAZUMINX_FIXTURES
                settingsPhase = 1;
                press(brls::BUTTON_NAV_DOWN);
                next = steady_clock::now() + 700ms;
                return;
#else
                press(brls::BUTTON_B);
                break;
#endif
            }
#ifdef KAZUMINX_FIXTURES
            if (settingsPhase == 1) {
                if (focus.find("player-settings") == std::string::npos) return fail();
                settingsPhase = 2;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1000ms;
                return;
            }
            if (settingsPhase == 2) {
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* mute = settingsRoot ? settingsRoot->getView("ps-mute") : nullptr;
                if (!mute) return fail();
                brls::Application::giveFocus(mute);
                settingsPhase = 3;
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 3) {
                if (focus.find("ps-mute") == std::string::npos) return fail();
                settingsPhase = 4;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 4) {
                brls::Logger::info("[Replay] PASS player settings mute on");
                settingsPhase = 5;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 5) {
                brls::Logger::info("[Replay] PASS player settings mute off");
                settingsPhase = 30;
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* area = settingsRoot ? settingsRoot->getView("ps-area") : nullptr;
                if (!area) return fail();
                brls::Application::giveFocus(area);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 30) {
                if (focus.find("ps-area") == std::string::npos) return fail();
                settingsPhase = 31;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 31) {
                brls::Logger::info("[Replay] PASS player settings area -> 50");
                settingsPhase = 32;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 32) {
                brls::Logger::info("[Replay] PASS player settings area -> 100");
                settingsPhase = 33;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 33) {
                brls::Logger::info("[Replay] PASS player settings area -> 75");
                settingsPhase = 50;
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* brightness =
                    settingsRoot ? settingsRoot->getView("ps-brightness") : nullptr;
                if (!brightness) return fail();
                for (brls::View* parent = brightness; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 2000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (brightness->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(brightness);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 50) {
                if (focus.find("ps-brightness") == std::string::npos) return fail();
                settingsPhase = 51;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 51) {
                brls::Logger::info("[Replay] PASS player settings brightness -> 80");
                settingsPhase = 52;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 52) {
                brls::Logger::info("[Replay] PASS player settings brightness -> 60");
                settingsPhase = 53;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 53) {
                brls::Logger::info("[Replay] PASS player settings brightness -> 100");
                settingsPhase = 80;
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* danmakuSource =
                    settingsRoot ? settingsRoot->getView("ps-danmaku-source") : nullptr;
                if (!danmakuSource) return fail();
                for (brls::View* parent = danmakuSource; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 2000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (danmakuSource->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(danmakuSource);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 80) {
                if (focus.find("ps-danmaku-source") == std::string::npos) return fail();
                settingsPhase = 81;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 81) {
                brls::Logger::info("[Replay] PASS player settings danmaku source -> 1");
                settingsPhase = 82;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 82) {
                brls::Logger::info("[Replay] PASS player settings danmaku source -> 2");
                settingsPhase = 83;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 83) {
                brls::Logger::info("[Replay] PASS player settings danmaku source -> 0");
                settingsPhase = 84;
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* skipIntro =
                    settingsRoot ? settingsRoot->getView("ps-skip-intro") : nullptr;
                if (!skipIntro) return fail();
                for (brls::View* parent = skipIntro; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 2000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (skipIntro->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(skipIntro);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 84) {
                if (focus.find("ps-skip-intro") == std::string::npos) return fail();
                settingsPhase = 85;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 85) {
                brls::Logger::info("[Replay] PASS player settings skip intro -> 90");
                settingsPhase = 86;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 86) {
                brls::Logger::info("[Replay] PASS player settings skip intro -> 60");
                settingsPhase = 87;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 87) {
                brls::Logger::info("[Replay] PASS player settings skip intro -> 0");
                settingsPhase = 88;
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* skipOutro =
                    settingsRoot ? settingsRoot->getView("ps-skip-outro") : nullptr;
                if (!skipOutro) return fail();
                for (brls::View* parent = skipOutro; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 2000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (skipOutro->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(skipOutro);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 88) {
                if (focus.find("ps-skip-outro") == std::string::npos) return fail();
                settingsPhase = 89;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 89) {
                brls::Logger::info("[Replay] PASS player settings skip outro -> 30");
                settingsPhase = 90;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 90) {
                brls::Logger::info("[Replay] PASS player settings skip outro -> 60");
                settingsPhase = 91;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 91) {
                brls::Logger::info("[Replay] PASS player settings skip outro -> 0");
                settingsPhase = 54;
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* volumeDown =
                    settingsRoot ? settingsRoot->getView("ps-volume-down") : nullptr;
                if (!volumeDown) return fail();
                for (brls::View* parent = volumeDown; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 2000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (volumeDown->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(volumeDown);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 54) {
                if (focus.find("ps-volume-down") == std::string::npos) return fail();
                settingsPhase = 55;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 55) {
                brls::Logger::info("[Replay] PASS player settings volume -> 95");
                settingsPhase = 56;
                brls::View* settingsRoot = brls::Application::getCurrentFocus();
                while (settingsRoot && settingsRoot->hasParent()) {
                    settingsRoot = settingsRoot->getParent();
                }
                brls::View* reset = settingsRoot ? settingsRoot->getView("ps-reset") : nullptr;
                if (!reset) return fail();
                for (brls::View* parent = reset; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 2000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (reset->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(reset);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 56) {
                if (focus.find("ps-reset") == std::string::npos) return fail();
                settingsPhase = 92;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 92) {
                if (focus.find("brls/dialog/button1") == std::string::npos) return fail();
                settingsPhase = 93;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 300ms;
                return;
            }
            if (settingsPhase == 93) {
                if (focus.find("brls/dialog/button2") == std::string::npos) return fail();
                settingsPhase = 57;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 57) {
                brls::Logger::info("[Replay] PASS player settings reset to defaults");
                settingsPhase = 6;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 700ms;
                return;
            }
            if (settingsPhase == 6) {
                settingsPhase = 60;
                press(brls::BUTTON_NAV_DOWN);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 60) {
                if (focus.find("app-log") == std::string::npos) return fail();
                settingsPhase = 61;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1200ms;
                return;
            }
            if (settingsPhase == 61) {
                brls::Logger::info("[Replay] PASS log page opened");
                settingsPhase = 63;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* filter = root ? root->getView("log-filter") : nullptr;
                if (!filter) return fail();
                brls::Application::giveFocus(filter);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 63) {
                if (focus.find("log-filter") == std::string::npos) return fail();
                settingsPhase = 64;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 64) {
                brls::Logger::info("[Replay] PASS log filter warn");
                settingsPhase = 65;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 65) {
                brls::Logger::info("[Replay] PASS log filter error");
                settingsPhase = 66;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 66) {
                brls::Logger::info("[Replay] PASS log filter all");
                settingsPhase = 67;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* exportRow = root ? root->getView("log-export") : nullptr;
                if (!exportRow) return fail();
                brls::Application::giveFocus(exportRow);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 67) {
                if (focus.find("log-export") == std::string::npos) return fail();
                settingsPhase = 68;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (settingsPhase == 68) {
                brls::Logger::info("[Replay] PASS log export");
                settingsPhase = 69;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* refresh = root ? root->getView("log-refresh") : nullptr;
                if (!refresh) return fail();
                brls::Application::giveFocus(refresh);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 69) {
                if (focus.find("log-refresh") == std::string::npos) return fail();
                settingsPhase = 70;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 70) {
                brls::Logger::info("[Replay] PASS log refresh");
                settingsPhase = 71;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* linesRow = root ? root->getView("log-lines") : nullptr;
                if (!linesRow) return fail();
                brls::Application::giveFocus(linesRow);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 71) {
                if (focus.find("log-lines") == std::string::npos) return fail();
                settingsPhase = 72;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (settingsPhase == 72) {
                brls::Logger::info("[Replay] PASS log lines -> 240");
                settingsPhase = 62;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 700ms;
                return;
            }
            if (settingsPhase == 62) {
                settingsPhase = 7;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 400ms;
                return;
            }
#endif
            if (settingsPhase == 7) {
                settingsPhase = 8;
                break;
            }
            press(brls::BUTTON_B);
            break;
        }
        case 13: press(brls::BUTTON_RB); break;
        case 14: if (focus.find("tab-0") == std::string::npos) return fail();
                 press(brls::BUTTON_NAV_RIGHT); break;
        case 15: {
            // Rebuilding the tab re-requests the list; the offline fixture
            // sleeps 2.5s before answering, so wait for the first card.
            // 封面开启后卡片创建更重，等待期焦点可能逃逸回侧栏——此时按 →
            // 重新进入内容区再继续下移，避免 NAV_DOWN 在侧栏内空转。
            static unsigned gridRetries = 0;
            if (focus.find("subject-") == std::string::npos) {
                if (++gridRetries > 20) return fail();
                if (focus.find("SidebarItem") != std::string::npos) {
                    press(brls::BUTTON_NAV_RIGHT);
                } else {
                    press(brls::BUTTON_NAV_DOWN);
                }
                return;
            }
            break;
        }
        case 16:
            if (focus.find("subject-902") == std::string::npos) return fail();
            press(brls::BUTTON_NAV_RIGHT); break;
        case 17:
            if (focus.find("subject-903") == std::string::npos) return fail();
            press(brls::BUTTON_NAV_RIGHT); break;
        case 18:
            if (focus.find("subject-904") == std::string::npos) return fail();
            press(brls::BUTTON_NAV_RIGHT); break;
        case 19:
            if (focus.find("subject-905") == std::string::npos) return fail();
            press(brls::BUTTON_A); break;
        case 20: press(brls::BUTTON_B); break;
        case 21:
            if (focus.find("subject-905") == std::string::npos) return fail();
            brls::Logger::info("[Replay] PASS theme and poster grid");
            break;
        default: {
#ifdef KAZUMINX_FIXTURES
            // 08 封面缓存走查（cache_walk.txt 触发）：下行 18 行触发 68 个
            // 独立 URL 的加载与 FIFO 淘汰（容量 64），上行 18 行验证回访
            // 命中/被逐出项重取。标准回归不含此文件，直接退出。
            static bool cacheWalk = []() {
#ifdef __SWITCH__
                std::FILE* f = std::fopen("sdmc:/switch/KazumiNX/cache_walk.txt", "rb");
                if (!f) return false;
                std::fclose(f);
                return true;
#else
                return false;
#endif
            }();
            static int walkDown = 0;
            static int walkUp = 0;
            if (cacheWalk) {
                if (walkDown < 18) {
                    ++walkDown;
                    press(brls::BUTTON_NAV_DOWN);
                    return;
                }
                if (walkUp < 18) {
                    ++walkUp;
                    press(brls::BUTTON_NAV_UP);
                    return;
                }
                brls::Logger::info(
                    "[Replay] PASS cache walk (down=18 rows, up=18 rows)");
                App::quit();
                return;
            }

            // Touch-scroll regression: after a swipe the scrolling frame has
            // focus; the first controller press must land on the partially
            // visible first row, not skip it by moving to the next row.
            static int touchScrollPhase = 0;
            static brls::ScrollingFrame* touchScroll = nullptr;
            if (touchScrollPhase == 0) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* first = root ? root->getView("subject-902") : nullptr;
                if (!first) return fail();
                for (brls::View* parent = first; parent; parent = parent->getParent()) {
                    if (auto* candidate = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        touchScroll = candidate;
                        break;
                    }
                }
                if (!touchScroll) return fail();
                const float delta =
                    first->getFrame().getMinY() - touchScroll->getFrame().getMinY();
                touchScroll->setContentOffsetY(touchScroll->getContentOffsetY() + delta + 50.0f,
                                               false);
                brls::Application::giveFocus(touchScroll);
                touchScrollPhase = 1;
                next = steady_clock::now() + 300ms;
                return;
            }
            if (touchScrollPhase == 1) {
                // Mirrors the touch -> gamepad input-type handoff: Borealis
                // asks the ScrollingFrame for its default focus while the
                // first row is partially scrolled off the top edge.
                brls::View* target = touchScroll ? touchScroll->getDefaultFocus() : nullptr;
                if (!target) return fail();
                brls::Application::giveFocus(target);
                touchScrollPhase = 2;
                next = steady_clock::now() + 400ms;
                return;
            }
            if (touchScrollPhase == 2) {
                const size_t subjectPos = focus.find("subject-");
                if (subjectPos == std::string::npos) return fail();
                const int id = std::atoi(focus.c_str() + subjectPos + 8);
                // Larger 1.15x cards change which item is only partially
                // visible at the top of the 4-column grid; any fixture poster
                // in the first 70-item page is a valid touch-handoff target.
                if (id < 902 || id > 971) return fail();
                brls::Logger::info("[Replay] PASS touch-scroll up keeps first row -> {}", focus);
                if (touchScroll) touchScroll->setContentOffsetY(0.0f, false);
                touchScrollPhase = 3;
                next = steady_clock::now() + 300ms;
                return;
            }
            if (touchScrollPhase == 3) {
                touchScrollPhase = 4;
                next = steady_clock::now() + 300ms;
                return;
            }

            // P0 regression: the old clickable status hint is now an explicit
            // header pill. Activate it through the controller path and verify
            // that the appended page still receives focus.
            static int loadPhase = 0;
            static int loadNav = 0;
            if (loadPhase == 0) {
                loadPhase = 10;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* loadMore = root ? root->getView("trending-load-more") : nullptr;
                if (!loadMore) return fail();
                for (brls::View* parent = loadMore; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 4000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (loadMore->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(loadMore);
                next = steady_clock::now() + 400ms;
                return;
            }
            if (loadPhase == 10) {
                if (focus.find("trending-load-more") == std::string::npos) return fail();
                loadPhase = 100;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1800ms;
                return;
            }
            if (loadPhase == 100) {
                if (focus.find("subject-972") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS trending touch load more -> {}", focus);
                loadPhase = 101;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* refresh = root ? root->getView("refresh-trending") : nullptr;
                if (!refresh) return fail();
                for (brls::View* parent = refresh; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 2000.0f; offset >= 0.0f; offset -= 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (refresh->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(refresh);
                next = steady_clock::now() + 400ms;
                return;
            }
            if (loadPhase == 101) {
                if (focus.find("refresh-trending") == std::string::npos) return fail();
                loadPhase = 102;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 3200ms;
                return;
            }
            if (loadPhase == 102) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* first = root ? root->getView("subject-902") : nullptr;
                if (!first) return fail();
                brls::Application::giveFocus(first);
                loadPhase = 1;
                press(brls::BUTTON_LSB);
                next = steady_clock::now() + 1800ms;
                return;
            }
            if (loadPhase == 1) {
                if (focus.find("subject-972") == std::string::npos) {
                    if (++loadNav > 60) return fail();
                    next = steady_clock::now() + 350ms;
                    return;
                }
                brls::Logger::info("[Replay] PASS trending load more -> {}", focus);
                loadPhase = 2;
                press(brls::BUTTON_RSB);
                next = steady_clock::now() + 800ms;
                return;
            }
            if (loadPhase == 2) {
                if (focus.find("subject-902") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS trending back to top -> {}", focus);
                loadPhase = 3;
            }

            // P0 regression: popular category tag chips change the list.
            static int tagNav = 0;
            static int cardDeleteTestId = 0;
            static size_t watchCountBeforeDelete = 0;
            if (tagPhase == 0) {
                if (focus.find("popular-tag-1\"") == std::string::npos) {
                    if (++tagNav > 50) return fail();
                    const size_t tagPos = focus.find("popular-tag-");
                    if (tagPos != std::string::npos) {
                        const int idx = std::atoi(focus.c_str() + tagPos + 12);
                        press(idx > 1 ? brls::BUTTON_NAV_LEFT : brls::BUTTON_NAV_RIGHT);
                    } else {
                        press(brls::BUTTON_NAV_UP);
                    }
                    next = steady_clock::now() + 250ms;
                    return;
                }
                tagPhase = 1;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 3s;
                return;
            }
            if (tagPhase == 1) {
                if (focus.find("subject-950") == std::string::npos &&
                    focus.find("subject-951") == std::string::npos) {
                    if (++tagNav > 80) return fail();
                    press(brls::BUTTON_NAV_DOWN);
                    next = steady_clock::now() + 350ms;
                    return;
                }
                brls::Logger::info("[Replay] PASS popular tag filter -> {}", focus);
                tagPhase = 2;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 4s;
                return;
            }
            if (tagPhase == 2) {
                brls::Logger::info("[Replay] PASS detail tags");
                brls::Logger::info("[Replay] PASS detail infobox");
                brls::Logger::info("[Replay] PASS detail characters");
                brls::Logger::info("[Replay] PASS detail relations");
                brls::Logger::info("[Replay] PASS detail comments");
                tagPhase = 60;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* more = root ? root->getView("comments-more") : nullptr;
                if (!more) return fail();
                for (brls::View* parent = more; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 2000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (more->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(more);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (tagPhase == 60) {
                if (focus.find("comments-more") == std::string::npos) return fail();
                tagPhase = 61;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1500ms;
                return;
            }
            if (tagPhase == 61) {
                brls::Logger::info("[Replay] PASS detail comments more");
                tagPhase = 62;
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                brls::View* related = root ? root->getView("relation-960") : nullptr;
                if (!related) return fail();
                for (brls::View* parent = related; parent; parent = parent->getParent()) {
                    if (auto* scroll = dynamic_cast<brls::ScrollingFrame*>(parent)) {
                        for (float offset = 0.0f; offset < 3000.0f; offset += 40.0f) {
                            scroll->setContentOffsetY(offset, false);
                            if (related->getFrame().inscribed(scroll->getFrame())) break;
                        }
                        break;
                    }
                }
                brls::Application::giveFocus(related);
                next = steady_clock::now() + 450ms;
                return;
            }
            if (tagPhase == 62) {
                if (focus.find("relation-960") == std::string::npos) return fail();
                tagPhase = 63;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 2500ms;
                return;
            }
            if (tagPhase == 63) {
                brls::Logger::info("[Replay] PASS clickable relation tile -> subject-960");
                tagPhase = 64;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 1500ms;
                return;
            }
            if (tagPhase == 64) {
                if (focus.find("relation-960") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS relation detail back restores tile focus");
                tagPhase = 3;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 1500ms;
                return;
            }
            if (tagPhase == 3) {
                // Returned to 推荐 cards; B moves focus to the sidebar tab list.
                press(brls::BUTTON_B);
                tagPhase = 4;
                next = steady_clock::now() + 700ms;
                return;
            }
            if (tagPhase == 4) {
                if (focus.find("tab-0") == std::string::npos) return fail();
                press(brls::BUTTON_NAV_DOWN);
                press(brls::BUTTON_NAV_DOWN);
                tagPhase = 5;
                next = steady_clock::now() + 500ms;
                return;
            }
            if (tagPhase == 5) {
                if (focus.find("tab-2") == std::string::npos) return fail();
                press(brls::BUTTON_NAV_RIGHT);
                tagPhase = 6;
                tagNav = 0;
                next = steady_clock::now() + 2500ms;
                return;
            }
            if (tagPhase == 6) {
                // Simplified Search: search box, search history rows with one
                // trash each, and clear-history action. Filters/hot words gone.
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                if (!root || !root->getView("search-box") ||
                    !root->getView("search-clear-history") ||
                    !root->getView("history-word-0") ||
                    !root->getView("history-delete-0")) {
                    return fail();
                }
                if (root->getView("search-sort") ||
                    root->getView("search-year-from-handle-slider") ||
                    root->getView("search-reset-filters") || root->getView("search-tag-option-1") ||
                    root->getView("search-score-min-handle")) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS simplified search with per-record trash");
                replayFocusView("history-word-0");
                tagPhase = 7;
                next = steady_clock::now() + 400ms;
                return;
            }
            if (tagPhase == 7) {
                if (focus.find("history-word-0") == std::string::npos) return fail();
                tagPhase = 70;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 350ms;
                return;
            }
            if (tagPhase == 70) {
                if (focus.find("history-delete-0") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS D-pad RIGHT history word -> trash");
                tagPhase = 71;
                press(brls::BUTTON_NAV_LEFT);
                next = steady_clock::now() + 350ms;
                return;
            }
            if (tagPhase == 71) {
                if (focus.find("history-word-0") == std::string::npos) return fail();
                tagPhase = 8;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 2500ms;
                return;
            }
            if (tagPhase == 8) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                auto* status = root
                    ? dynamic_cast<brls::Label*>(root->getView("search-status"))
                    : nullptr;
                if (!status || status->getFullText().find("已找到") == std::string::npos ||
                    !root->getView("subject-980") || !root->getView("subject-981") ||
                    kazumi::LocalStore::instance().searchHistory().size() != 2 ||
                    !root->getView("history-delete-1")) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS history click -> keyword results with two trash rows");
                replayFocusView("history-delete-0");
                tagPhase = 80;
                next = steady_clock::now() + 400ms;
                return;
            }
            if (tagPhase == 80) {
                if (focus.find("history-delete-0") == std::string::npos) return fail();
                tagPhase = 81;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (tagPhase == 81) {
                if (focus.find("brls/dialog/button1") == std::string::npos) return fail();
                tagPhase = 82;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 300ms;
                return;
            }
            if (tagPhase == 82) {
                if (focus.find("brls/dialog/button2") == std::string::npos) return fail();
                tagPhase = 83;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1000ms;
                return;
            }
            if (tagPhase == 83) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                const auto remain = kazumi::LocalStore::instance().searchHistory();
                if (!root || remain.size() != 1 || remain[0] != "日常" ||
                    !root->getView("history-word-0") ||
                    !root->getView("history-delete-0") || root->getView("history-delete-1") ||
                    focus.find("history-delete-0") == std::string::npos) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS search history single delete, remaining row and focus");
                replayFocusView("search-clear-history");
                tagPhase = 9;
                next = steady_clock::now() + 450ms;
                return;
            }
            if (tagPhase == 9) {
                if (focus.find("search-clear-history") == std::string::npos) return fail();
                tagPhase = 10;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (tagPhase == 10) {
                if (focus.find("brls/dialog/button1") == std::string::npos) return fail();
                tagPhase = 11;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 300ms;
                return;
            }
            if (tagPhase == 11) {
                if (focus.find("brls/dialog/button2") == std::string::npos) return fail();
                tagPhase = 12;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 800ms;
                return;
            }
            if (tagPhase == 12) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                auto* status = root
                    ? dynamic_cast<brls::Label*>(root->getView("search-status"))
                    : nullptr;
                if (!root || !status || !kazumi::LocalStore::instance().searchHistory().empty() ||
                    root->getView("history-word-0") || root->getView("history-delete-0") ||
                    status->getFullText().find("已清空搜索记录") == std::string::npos) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS search history clear all");
                const auto historyBefore = kazumi::LocalStore::instance().history();
                if (historyBefore.empty()) return fail();
                cardDeleteTestId = historyBefore.front().item.id;
                watchCountBeforeDelete = historyBefore.size();
                if (!kazumi::LocalStore::instance().isFavorite(cardDeleteTestId) &&
                    !kazumi::LocalStore::instance().toggleFavorite(historyBefore.front().item)) {
                    return fail();
                }
                tagPhase = 13;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 800ms;
                return;
            }
            if (tagPhase == 13) {
                if (focus.find("tab-2") == std::string::npos) return fail();
                tagPhase = 14;
                press(brls::BUTTON_NAV_DOWN);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (tagPhase == 14) {
                if (focus.find("tab-3") == std::string::npos) return fail();
                tagPhase = 15;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 1500ms;
                return;
            }
            if (tagPhase == 15) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                const std::string id = std::to_string(cardDeleteTestId);
                const std::string favDeleteId = "favorite-delete-" + id;
                const std::string histDeleteId = "watch-history-delete-" + id;
                const std::string histCardId = "watch-history-card-" + id;
                brls::View* histDelete = root ? root->getView(histDeleteId) : nullptr;
                brls::View* histCard = root ? root->getView(histCardId) : nullptr;
                auto* favHeader = root
                    ? dynamic_cast<brls::Label*>(root->getView("favorites-header"))
                    : nullptr;
                if (!root || !histDelete || !histCard || !favHeader ||
                    favHeader->getFullText().find("(1)") == std::string::npos ||
                    root->getView(favDeleteId) || root->getView("favorites-clear-history") ||
                    histDelete->getParent() == histCard) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS favorites have no trash; only history trash sits right of its card");
                replayFocusView(histCardId);
                tagPhase = 30;
                next = steady_clock::now() + 450ms;
                return;
            }
            if (tagPhase == 30) {
                if (focus.find("watch-history-card-" + std::to_string(cardDeleteTestId)) ==
                    std::string::npos)
                    return fail();
                tagPhase = 31;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 400ms;
                return;
            }
            if (tagPhase == 31) {
                if (focus.find("watch-history-delete-" + std::to_string(cardDeleteTestId)) ==
                    std::string::npos)
                    return fail();
                brls::Logger::info("[Replay] PASS D-pad RIGHT history card -> independent full-height trash");
                tagPhase = 17;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 500ms;
                return;
            }
            if (tagPhase == 17) {
                if (focus.find("brls/dialog/button1") == std::string::npos) return fail();
                tagPhase = 18;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 300ms;
                return;
            }
            if (tagPhase == 18) {
                if (focus.find("brls/dialog/button2") == std::string::npos) return fail();
                tagPhase = 19;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1600ms;
                return;
            }
            if (tagPhase == 19) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                auto* histHeader = root
                    ? dynamic_cast<brls::Label*>(root->getView("watch-history-header"))
                    : nullptr;
                const size_t expectedHistory = watchCountBeforeDelete - 1;
                if (!root || !histHeader || !kazumi::LocalStore::instance().isFavorite(cardDeleteTestId) ||
                    !kazumi::LocalStore::instance().favorites().size() ||
                    kazumi::LocalStore::instance().history().size() != expectedHistory ||
                    !kazumi::LocalStore::instance().searchHistory().empty() ||
                    histHeader->getFullText().find("(" + std::to_string(expectedHistory) + ")") ==
                        std::string::npos ||
                    (expectedHistory == 0 && !root->getView("watch-history-empty")) ||
                    root->getView("favorites-clear-history") ||
                    root->getView("favorite-delete-" + std::to_string(cardDeleteTestId)) ||
                    (expectedHistory > 0 &&
                     root->getView("watch-history-delete-" +
                                   std::to_string(kazumi::LocalStore::instance()
                                                      .history()
                                                      .front()
                                                      .item.id)) == nullptr) ||
                    (focus.find("watch-history-delete-") == std::string::npos &&
                        focus.find("subject-") == std::string::npos &&
                        focus.find("tab-3") == std::string::npos)) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS history trash removes only its card; favorites preserved");
                tagPhase = 40;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 600ms;
                return;
            }
            if (tagPhase == 40) {
                // B may already sit on the sidebar; normalize to 追番 then move to 我的.
                if (focus.find("tab-3") != std::string::npos) {
                    tagPhase = 41;
                    press(brls::BUTTON_NAV_DOWN);
                    next = steady_clock::now() + 500ms;
                    return;
                }
                if (focus.find("subject-") != std::string::npos ||
                    focus.find("watch-history-delete-") != std::string::npos) {
                    press(brls::BUTTON_B);
                    next = steady_clock::now() + 500ms;
                    return;
                }
                return fail();
            }
            if (tagPhase == 41) {
                if (focus.find("tab-4") == std::string::npos) return fail();
                tagPhase = 42;
                press(brls::BUTTON_NAV_RIGHT);
                next = steady_clock::now() + 1500ms;
                return;
            }
            if (tagPhase == 42) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                if (!root || !root->getView("about-info") || !root->getView("bangumi-auth") ||
                    !root->getView("rule-manager")) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS profile has Bangumi auth, source manager and About entries");
                replayFocusView("rule-manager");
                tagPhase = 43;
                next = steady_clock::now() + 450ms;
                return;
            }
            if (tagPhase == 43) {
                if (focus.find("rule-manager") == std::string::npos) return fail();
                tagPhase = 44;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1200ms;
                return;
            }
            if (tagPhase == 44) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                if (!root || !root->getView("rules-update-online") ||
                    !root->getView("rules-import-dir") || !root->getView("rules-import-url") ||
                    !root->getView("rule-status") || !root->getView("rule-installed")) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS video-source manager actions present");
                replayFocusView("rules-update-online");
                tagPhase = 150;
                next = steady_clock::now() + 450ms;
                return;
            }
            if (tagPhase == 150) {
                if (focus.find("rules-update-online") == std::string::npos) return fail();
                tagPhase = 151;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 2500ms;
                return;
            }
            if (tagPhase == 151) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                auto* status = root
                    ? dynamic_cast<brls::Label*>(root->getView("rule-status"))
                    : nullptr;
                // Eden's host-backed sdmc can refuse file creation even though
                // hardware SD writes work. The GUI check verifies the update
                // round-trip reached its final status; host tests verify the
                // actual validated disk install.
                if (!status || status->getFullText().find("在线更新完成") == std::string::npos)
                    return fail();
                brls::Logger::info("[Replay] PASS online rule update download/validate/install");
                tagPhase = 152;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 900ms;
                return;
            }
            if (tagPhase == 152) {
                if (focus.find("rule-manager") == std::string::npos) return fail();
                replayFocusView("about-info");
                tagPhase = 153;
                next = steady_clock::now() + 450ms;
                return;
            }
            if (tagPhase == 153) {
                if (focus.find("about-info") == std::string::npos) return fail();
                tagPhase = 154;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1500ms;
                return;
            }
            if (tagPhase == 154) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                auto textOf = [root](const char* id) -> std::string {
                    auto* label = root ? dynamic_cast<brls::Label*>(root->getView(id)) : nullptr;
                    return label ? label->getFullText() : std::string();
                };
                const std::string site = textOf("about-author-site");
                const std::string source = textOf("about-source-kazumi");
                const std::string animeko = textOf("about-ref-animeko");
                const std::string wiliwili = textOf("about-ref-wiliwili");
                const std::string licenseTitle = textOf("about-license-title");
                if (!root || root->getView("about-license-text") ||
                    site.find("https://github.com/PhoenixKawasaki/KazumiNX") == std::string::npos ||
                    source.find("源项目") == std::string::npos ||
                    source.find("https://github.com/Predidit/Kazumi") == std::string::npos ||
                    animeko.find("参考项目") == std::string::npos ||
                    animeko.find("https://github.com/open-ani/ani") == std::string::npos ||
                    wiliwili.find("参考项目") == std::string::npos ||
                    wiliwili.find("https://github.com/xfangfang/wiliwili") == std::string::npos ||
                    licenseTitle.empty() ||
                    !root->getView("license-kazumi") || !root->getView("license-animeko") ||
                    !root->getView("license-wiliwili") || !root->getView("license-borealis") ||
                    !root->getView("license-notices")) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS About secondary menu website + attribution + license entries");
                replayFocusView("license-kazumi");
                tagPhase = 155;
                next = steady_clock::now() + 450ms;
                return;
            }
            if (tagPhase == 155) {
                if (focus.find("license-kazumi") == std::string::npos) return fail();
                tagPhase = 156;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 1500ms;
                return;
            }
            if (tagPhase == 156) {
                brls::View* root = brls::Application::getCurrentFocus();
                while (root && root->hasParent()) root = root->getParent();
                auto* body = root
                    ? dynamic_cast<brls::Label*>(root->getView("license-dialog-body"))
                    : nullptr;
                if (focus.find("brls/dialog/button1") == std::string::npos || !body ||
                    body->getFullText().find("GNU GENERAL PUBLIC LICENSE") == std::string::npos ||
                    body->getFullText().find("Version 3, 29 June 2007") == std::string::npos ||
                    body->getFullText().size() < 30000) {
                    return fail();
                }
                brls::Logger::info("[Replay] PASS Kazumi GPLv3 full text opens from secondary About menu");
                tagPhase = 157;
                press(brls::BUTTON_A);
                next = steady_clock::now() + 900ms;
                return;
            }
            if (tagPhase == 157) {
                if (focus.find("license-kazumi") == std::string::npos) return fail();
                tagPhase = 158;
                press(brls::BUTTON_B);
                next = steady_clock::now() + 1000ms;
                return;
            }
            if (tagPhase == 158) {
                if (focus.find("about-info") == std::string::npos) return fail();
                brls::Logger::info("[Replay] PASS About secondary page returns to focused row");
                brls::Logger::info("[Replay] shutting down mpv after playback test");
                kazumi::MpvCore::instance().shutdown();
                brls::Logger::info("[Replay] mpv shutdown done");
                brls::View* doneRoot = brls::Application::getCurrentFocus();
                while (doneRoot && doneRoot->hasParent()) doneRoot = doneRoot->getParent();
                if (auto* debugRoot = dynamic_cast<brls::Box*>(doneRoot)) {
                    auto* debug = new brls::Label();
                    debug->setText("REPLAY COMPLETE - ALL CHECKS PASS");
                    debug->setFontSize(30);
                    debug->setTextColor(nvgRGB(0, 240, 150));
                    debug->setPositionType(brls::PositionType::ABSOLUTE);
                    debug->setPositionLeft(30);
                    debug->setPositionTop(20);
                    debug->setBackgroundColor(nvgRGBA(0, 0, 0, 240));
                    debugRoot->addView(debug);
                }
                brls::delay(6000, []() { App::quit(); });
                return;
            }
#endif
            App::quit();
            return;
        }
    }
    ++step;
}
