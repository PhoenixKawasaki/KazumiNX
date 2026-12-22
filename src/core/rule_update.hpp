#pragma once

#include <string>
#include <vector>

namespace kazumi {

// Names from a KazumiRules index.json array. Entries are trimmed and only
// path-safe simple names are returned; duplicate names are ignored.
std::vector<std::string> parseRuleIndexNames(const std::string& jsonText);

// Validate a Kazumi rule JSON and save it to <directory>/<rule.name>.json.
// Creates directories as needed and refuses path traversal/unsafe names.
bool installRuleFromText(const std::string& directory, const std::string& jsonText,
                         std::string* installedName = nullptr,
                         std::string* error = nullptr);

// Number of installed/imported rule files in a directory (index.json ignored).
int countRuleFiles(const std::string& directory);

}  // namespace kazumi
