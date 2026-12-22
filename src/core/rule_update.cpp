#include "core/rule_update.hpp"

#include <algorithm>
#include <cctype>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <set>
#include <sys/stat.h>

#include <nlohmann/json.hpp>

#include "core/rule_engine.hpp"

namespace kazumi {
namespace {

using json = nlohmann::json;

bool safeRuleName(const std::string& name) {
    if (name.empty() || name.size() > 80 || name == "." || name == ".." ||
        name == "index")
        return false;
    for (unsigned char c : name) {
        if (!(std::isalnum(c) || c == '-' || c == '_' || c == '.')) return false;
    }
    return name.find("..") == std::string::npos;
}

bool ensureDirectory(const std::string& path) {
    if (path.empty()) return false;
    // Switch paths carry the "sdmc:" device prefix, so create the full path
    // directly instead of splitting it into POSIX-looking path components.
    if (mkdir(path.c_str(), 0777) == 0) return true;
    // libnx's stat on a devoptab path can fail even when the directory is
    // usable; opendir is the authoritative check on both Switch and host.
    DIR* dp = opendir(path.c_str());
    if (!dp) return false;
    closedir(dp);
    return true;
}

}  // namespace

std::vector<std::string> parseRuleIndexNames(const std::string& jsonText) {
    std::vector<std::string> names;
    try {
        const auto root = json::parse(jsonText);
        if (!root.is_array()) return names;
        std::set<std::string> seen;
        for (const auto& entry : root) {
            if (!entry.is_object() || !entry.contains("name") ||
                !entry["name"].is_string())
                continue;
            std::string name = entry["name"].get<std::string>();
            if (safeRuleName(name) && seen.insert(name).second) names.push_back(name);
        }
    } catch (...) {
    }
    return names;
}

bool installRuleFromText(const std::string& directory, const std::string& jsonText,
                         std::string* installedName, std::string* error) {
    if (error) error->clear();
    const auto parsed = RuleEngine::parseRuleJson(jsonText);
    if (!parsed.ok()) {
        if (error) *error = parsed.error.empty() ? "invalid rule JSON" : parsed.error;
        return false;
    }
    const std::string& name = parsed.rule.name;
    if (!safeRuleName(name)) {
        if (error) *error = "unsafe or missing rule name";
        return false;
    }
    if (!ensureDirectory(directory)) {
        if (error) *error = "cannot create rules directory";
        return false;
    }
    const std::string path = directory + "/" + name + ".json";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "cannot write rule file";
        return false;
    }
    out.write(jsonText.data(), static_cast<std::streamsize>(jsonText.size()));
    if (!out.good()) {
        if (error) *error = "failed to write rule file";
        return false;
    }
    if (installedName) *installedName = name;
    return true;
}

int countRuleFiles(const std::string& directory) {
    DIR* dp = opendir(directory.c_str());
    if (!dp) return 0;
    int count = 0;
    while (struct dirent* ent = readdir(dp)) {
        std::string name(ent->d_name);
        if (name.size() > 5 && name != "index.json" &&
            name.compare(name.size() - 5, 5, ".json") == 0)
            ++count;
    }
    closedir(dp);
    return count;
}

}  // namespace kazumi
