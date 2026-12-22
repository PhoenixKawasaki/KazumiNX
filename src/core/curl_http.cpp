#include "core/curl_http.hpp"

#include <curl/curl.h>

#include <cstdio>
#include <fstream>

namespace kazumi {
namespace {

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    const size_t total = size * nmemb;
    out->append(ptr, total);
    return total;
}

bool fileExists(const std::string& path) {
    if (path.empty()) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

const std::string& configuredProxy() {
    static const std::string proxy = []() {
        std::string line;
#if defined(__SWITCH__)
        std::ifstream f("sdmc:/switch/KazumiNX/proxy.txt");
        if (f.is_open()) {
            while (std::getline(f, line)) {
                while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) {
                    line.pop_back();
                }
                if (!line.empty() && line[0] != '#') break;
                line.clear();
            }
        }
#endif
        return line;
    }();
    return proxy;
}

}  // namespace

CurlHttpClient::CurlHttpClient(std::string caBundlePath)
    : caBundlePath_(std::move(caBundlePath)) {
    if (caBundlePath_.empty()) {
        const std::string romfsCa = "romfs:/cacert.pem";
        if (fileExists(romfsCa)) {
            caBundlePath_ = romfsCa;
        }
    }
}

HttpResponse CurlHttpClient::send(const HttpRequest& req) {
    HttpResponse resp;
    CURL* curl = curl_easy_init();
    if (!curl) {
        resp.error = "curl_easy_init failed";
        return resp;
    }

    struct curl_slist* headers = nullptr;
    bool hasUa = false;
    for (const auto& [k, v] : req.headers) {
        if (k == "User-Agent" || k == "user-agent") hasUa = true;
        std::string line = k + ": " + v;
        headers = curl_slist_append(headers, line.c_str());
    }
    if (!hasUa) {
        headers = curl_slist_append(headers, "User-Agent: KazumiNX/0.2 (Nintendo Switch)");
    }

    curl_easy_setopt(curl, CURLOPT_URL, req.url.c_str());
    const auto& proxy = configuredProxy();
    if (!proxy.empty()) {
        curl_easy_setopt(curl, CURLOPT_PROXY, proxy.c_str());
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    const long timeout = req.timeoutSec > 0 ? req.timeoutSec : 15L;
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, timeout < 10 ? timeout : 10L);
#ifdef __SWITCH__
    curl_easy_setopt(curl, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
#endif
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp.body);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);

    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    if (!caBundlePath_.empty()) {
        curl_easy_setopt(curl, CURLOPT_CAINFO, caBundlePath_.c_str());
    }

    if (req.method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, req.body.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(req.body.size()));
    }

    char detail[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, detail);
    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        resp.error = detail[0] ? detail : curl_easy_strerror(rc);
        if (rc == CURLE_OPERATION_TIMEDOUT) {
            double dns = 0, tcp = 0, tls = 0;
            curl_easy_getinfo(curl, CURLINFO_NAMELOOKUP_TIME, &dns);
            curl_easy_getinfo(curl, CURLINFO_CONNECT_TIME, &tcp);
            curl_easy_getinfo(curl, CURLINFO_APPCONNECT_TIME, &tls);
            const char* stage = !dns ? "DNS" : !tcp ? "TCP" :
                (!tls && req.url.starts_with("https://")) ? "TLS" : "HTTP";
            resp.error = std::string(stage) + " timeout: " + resp.error;
        }
    } else {
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        resp.statusCode = static_cast<int>(code);
    }

    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return resp;
}

}  // namespace kazumi
