#pragma once

#include "core/http.hpp"

namespace kazumi {

// IHttpClient for Bangumi public API hosts. Tries the pinned-IP BoringSSL ECH
// transport first (the only working bgm route on the physical test network),
// then falls back to curl on a transport failure.
class EchHttpClient : public IHttpClient {
public:
    HttpResponse send(const HttpRequest& req) override;
};

}  // namespace kazumi
