#include "core/ech_http_client.hpp"

#include <borealis/core/logger.hpp>

#include "core/curl_http.hpp"
#include "core/ech_client.hpp"

namespace kazumi {

HttpResponse EchHttpClient::send(const HttpRequest& req) {
    // The physical Switch network blocks direct/proxy TCP to bgm.tv but the
    // pinned-IP ECH transport answers for /v0/me, search and /v0/subjects.
    // Try ECH first and fall back to curl only on a transport failure.
    if (EchClient::eligibleHost(req.url)) {
        auto er = EchClient::request(req.method, req.url, req.headers, req.body, req.timeoutSec);
        if (er.statusCode > 0) {
            brls::Logger::info("EchHttpClient {} {} -> HTTP {} bytes={} ech_accepted={}",
                               req.method, req.url, er.statusCode, er.body.size(),
                               er.echAccepted ? 1 : 0);
            HttpResponse out;
            out.statusCode = er.statusCode;
            out.body = std::move(er.body);
            return out;
        }
        brls::Logger::warning("EchHttpClient {} {} ECH failed: {}; fallback curl",
                              req.method, req.url, er.error);
    }
    CurlHttpClient fallback;
    return fallback.send(req);
}

}  // namespace kazumi
