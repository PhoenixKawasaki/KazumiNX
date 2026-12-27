#pragma once

#include <string>

#include "core/http.hpp"

namespace kazumi {

// Deterministic cache name for a remote subtitle URL. Uses the same FNV-1a
// 64-bit naming scheme as the cover disk cache; no remote URL is placed in a
// filesystem path directly.
std::string subtitleCacheFileName(const std::string& url);
std::string subtitleCachePath(const std::string& url);

// A downloaded caption must be real text, not an HTML challenge/error page.
bool looksLikeVttSubtitle(const std::string& text);

// Checks the SD cache first, otherwise downloads and validates the caption,
// then writes it through a temporary file. This is intentionally synchronous;
// the detail page calls it on its worker thread.
bool prepareEnglishSubtitle(IHttpClient& http, const std::string& url,
                            const HeaderList& headers, std::string* localPath,
                            std::string* error = nullptr);

}  // namespace kazumi
