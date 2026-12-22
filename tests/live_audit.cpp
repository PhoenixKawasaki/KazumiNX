#include <borealis.hpp>
#include <chrono>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "view/mpv_core.hpp"

// Real-network replay harness for Eden (KAZUMINX_UI_TEST=ON, FIXTURES=OFF).
// It never fakes HTTP. A text script on SD controls the same controller-button
// path as a player so the release code is exercised with real trends/details,
// real source resolution, real mpv playback and real danmaku endpoints.
//
// sdmc:/switch/KazumiNX/audit_keys.txt syntax (one command per line):
//   W <ms>       wait
//   P <BUTTON>   press controller button, optional "<ms>" wait after it
//   Q            shutdown mpv and quit
// Supported buttons: A B X Y LEFT RIGHT UP DOWN L R.
namespace {

struct AuditCommand {
    char kind = 'W';
    brls::ControllerButton button = brls::BUTTON_A;
    int waitMs = 500;
};

bool parseButton(const std::string& name, brls::ControllerButton& out) {
    if (name == "A") out = brls::BUTTON_A;
    else if (name == "B") out = brls::BUTTON_B;
    else if (name == "X") out = brls::BUTTON_X;
    else if (name == "Y") out = brls::BUTTON_Y;
    else if (name == "LEFT") out = brls::BUTTON_NAV_LEFT;
    else if (name == "RIGHT") out = brls::BUTTON_NAV_RIGHT;
    else if (name == "UP") out = brls::BUTTON_NAV_UP;
    else if (name == "DOWN") out = brls::BUTTON_NAV_DOWN;
    else if (name == "L") out = brls::BUTTON_LB;
    else if (name == "R") out = brls::BUTTON_RB;
    else return false;
    return true;
}

std::vector<AuditCommand> loadCommands() {
    std::vector<AuditCommand> out;
    std::ifstream file("sdmc:/switch/KazumiNX/audit_keys.txt");
    std::string line;
    while (std::getline(file, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string op;
        in >> op;
        if (op == "W") {
            AuditCommand c;
            c.kind = 'W';
            in >> c.waitMs;
            out.push_back(c);
        } else if (op == "P") {
            AuditCommand c;
            c.kind = 'P';
            std::string name;
            in >> name;
            if (!parseButton(name, c.button)) continue;
            if (!(in >> c.waitMs)) c.waitMs = 500;
            out.push_back(c);
        } else if (op == "Q") {
            AuditCommand c;
            c.kind = 'Q';
            out.push_back(c);
        }
    }
    return out;
}

}  // namespace

void replayFrame() {
    using namespace std::chrono;
    using App = brls::Application;
    static std::vector<AuditCommand> commands;
    static size_t index = 0;
    static bool loaded = false;
    static bool done = false;
    static auto next = steady_clock::now() + 3s;
    if (done || steady_clock::now() < next || App::isInputBlocks()) return;

    auto* view = App::getCurrentFocus();
    const std::string focus = view ? view->describe() : std::string("none");
    if (!loaded) {
        commands = loadCommands();
        loaded = true;
        brls::Logger::info("[LiveAudit] loaded commands={}", commands.size());
        if (commands.empty()) {
            done = true;
            App::quit();
            return;
        }
    }
    if (index >= commands.size()) {
        brls::Logger::info("[LiveAudit] script finished focus={}", focus);
        done = true;
        brls::Logger::info("[LiveAudit] shutting down mpv");
        kazumi::MpvCore::instance().shutdown();
        brls::Logger::info("[LiveAudit] mpv shutdown done");
        App::quit();
        return;
    }
    const AuditCommand cmd = commands[index++];
    if (cmd.kind == 'P') {
        brls::Logger::info("[LiveAudit] step={} press focus={}", index - 1, focus);
        App::onControllerButtonPressed(cmd.button, false);
        next = steady_clock::now() + milliseconds(cmd.waitMs);
    } else if (cmd.kind == 'W') {
        brls::Logger::info("[LiveAudit] step={} wait {}ms focus={}", index - 1, cmd.waitMs, focus);
        next = steady_clock::now() + milliseconds(cmd.waitMs);
    } else {
        brls::Logger::info("[LiveAudit] step={} quit focus={}", index - 1, focus);
        done = true;
        kazumi::MpvCore::instance().shutdown();
        brls::Logger::info("[LiveAudit] mpv shutdown done");
        App::quit();
    }
}
