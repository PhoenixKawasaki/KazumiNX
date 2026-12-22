#pragma once

#include <string>
#include <utility>
#include <vector>

namespace kazumi {

using HeaderList = std::vector<std::pair<std::string, std::string>>;

struct HttpRequest {
    std::string method = "GET";
    std::string url;
    HeaderList headers;
    std::string body;
    int timeoutSec = 15;
};

struct HttpResponse {
    int statusCode = 0;
    std::string body;
    std::string error;

    [[nodiscard]] bool ok() const {
        return error.empty() && statusCode >= 200 && statusCode < 300;
    }
};

class IHttpClient {
public:
    virtual ~IHttpClient() = default;
    virtual HttpResponse send(const HttpRequest& req) = 0;
};

}  // namespace kazumi
