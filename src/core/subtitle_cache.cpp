#include "core/subtitle_cache.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#include "core/http.hpp"
#include "core/i18n.hpp"

namespace kazumi {
namespace {

std::string fnv64Hex(const std::string& text) {
    uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(hash));
    return buf;
}

bool ensureDirectory(const std::string& path) {
    struct stat st {};
    if (stat(path.c_str(), &st) == 0) return S_ISDIR(st.st_mode);
    return mkdir(path.c_str(), 0777) == 0 || errno == EEXIST;
}

bool readTextFile(const std::string& path, std::string* out) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    *out = ss.str();
    return !out->empty();
}

}  // namespace

std::string subtitleCacheFileName(const std::string& url) {
    return fnv64Hex(url) + ".vtt";
}

std::string subtitleCachePath(const std::string& url) {
    return "sdmc:/switch/KazumiNX/cache/subtitles/" + subtitleCacheFileName(url);
}

bool looksLikeVttSubtitle(const std::string& text) {
    size_t start = 0;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        start = 3;
    }
    while (start < text.size() &&
           (text[start] == '\r' || text[start] == '\n' || text[start] == ' ' ||
            text[start] == '\t')) {
        ++start;
    }
    return text.compare(start, 6, "WEBVTT") == 0 &&
           text.find("-->") != std::string::npos;
}

bool prepareEnglishSubtitle(IHttpClient& http, const std::string& url,
                            const HeaderList& headers, std::string* localPath,
                            std::string* error) {
    if (localPath) localPath->clear();
    if (url.empty()) {
        if (error) *error = uiText("英文字幕地址为空");
        return false;
    }
    const std::string path = subtitleCachePath(url);
    std::string cached;
    if (readTextFile(path, &cached) && looksLikeVttSubtitle(cached)) {
        if (localPath) *localPath = path;
        return true;
    }

    HttpRequest request;
    request.url = url;
    request.timeoutSec = 25;
    request.headers = headers;
    const HttpResponse response = http.send(request);
    if (!response.ok()) {
        if (error) {
            *error = response.error.empty() ? "HTTP " + std::to_string(response.statusCode)
                                            : response.error;
        }
        return false;
    }
    if (!looksLikeVttSubtitle(response.body)) {
        if (error) *error = uiText("英文字幕不是有效的 WebVTT");
        return false;
    }

    if (!ensureDirectory("sdmc:/switch/KazumiNX") ||
        !ensureDirectory("sdmc:/switch/KazumiNX/cache") ||
        !ensureDirectory("sdmc:/switch/KazumiNX/cache/subtitles")) {
        if (error) *error = uiText("无法创建英文字幕缓存目录");
        return false;
    }
    const std::string temporary = path + ".tmp";
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        if (error) *error = uiText("无法写入英文字幕缓存");
        return false;
    }
    out.write(response.body.data(), static_cast<std::streamsize>(response.body.size()));
    out.close();
    if (!out) {
        std::remove(temporary.c_str());
        if (error) *error = uiText("英文字幕缓存写入失败");
        return false;
    }
    if (std::rename(temporary.c_str(), path.c_str()) != 0) {
        std::remove(temporary.c_str());
        if (error) *error = uiText("英文字幕缓存替换失败");
        return false;
    }
    if (localPath) *localPath = path;
    return true;
}

}  // namespace kazumi
