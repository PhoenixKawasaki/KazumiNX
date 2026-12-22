#pragma once

#include "core/http.hpp"

namespace kazumi {

class CurlHttpClient : public IHttpClient {
public:
    explicit CurlHttpClient(std::string caBundlePath = {});
    ~CurlHttpClient() override = default;

    HttpResponse send(const HttpRequest& req) override;

private:
    std::string caBundlePath_;
};

}  // namespace kazumi
