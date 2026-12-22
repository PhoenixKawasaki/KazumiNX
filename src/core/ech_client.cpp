#include "core/ech_client.hpp"

#if defined(KAZUMINX_FIXTURES)

// ---- fixture 构建离线桩：ECH 路由恒失败，回退 curl/fixture 路径，保证回放确定性 ----
namespace kazumi {

bool EchClient::eligibleHost(const std::string& url) {
    return url.find("lain.bgm.tv/") != std::string::npos ||
           url.find("api.bgm.tv/") != std::string::npos ||
           url.find("next.bgm.tv/") != std::string::npos;
}

EchClient::Response EchClient::request(
    const std::string& method, const std::string& url,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::string& body, int timeoutSec) {
    (void)method;
    (void)url;
    (void)headers;
    (void)body;
    (void)timeoutSec;
    Response r;
    r.error = "ech offline (fixtures build)";
    return r;
}

EchClient::Response EchClient::get(
    const std::string& url, const std::vector<std::pair<std::string, std::string>>& headers,
    int timeoutSec) {
    return request("GET", url, headers, {}, timeoutSec);
}

}  // namespace kazumi

#elif defined(__SWITCH__)

#include "core/ech_client.hpp"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <mutex>

#include "core/curl_http.hpp"

extern "C" {
int nx_random_init(void);
int nx_random_path(void);
}

namespace kazumi {
namespace {

// crypto.cloudflare.com 的 ECHConfigList（public_name=cloudflare-ech.com，CF 全站共享）。
// 内置默认为 2026-12-14 alidns DoH 实测有效值；运行期优先 sdmc 覆盖与 DoH 刷新。
constexpr const char* kDefaultEclB64 =
    "AEX+DQBB0gAgACDbbX8YSHjFQvDCiYS0PNjiZup5EyHosEhjlMZ+gKsuVwAEAAEAAQASY2xvdWRm"
    "bGFyZS1lY2guY29tAAA=";
constexpr const char* kCfIp1 = "172.67.134.140";
constexpr const char* kCfIp2 = "104.21.6.61";
constexpr const char* kEclOverridePath = "sdmc:/switch/KazumiNX/ech.txt";
constexpr const char* kCaPath = "romfs:/cacert.pem";
constexpr const char* kDohUrl =
    "https://dns.alidns.com/resolve?name=crypto.cloudflare.com&type=HTTPS";

bool g_init = false;
std::vector<uint8_t> g_ecl;      // 解码后的 ECHConfigList
std::string g_eclSource;         // sdmc / doh / builtin
bool g_caLoaded = false;         // romfs CA 是否加载成功（决定是否做证书校验）

bool b64Decode(const char* in, std::vector<uint8_t>& out) {
    static const char* kTable =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int8_t rev[256];
    std::memset(rev, -1, sizeof rev);
    for (int i = 0; i < 64; ++i) rev[(uint8_t)kTable[i]] = (int8_t)i;
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    for (const char* p = in; *p; ++p) {
        const char c = *p;
        if (c == '=' || c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
        const int8_t v = rev[(uint8_t)c];
        if (v < 0) return false;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back((uint8_t)((acc >> bits) & 0xFF));
        }
    }
    return !out.empty();
}

bool readFileLine(const char* path, char* buf, size_t cap) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    size_t n = std::fread(buf, 1, cap - 1, f);
    std::fclose(f);
    buf[n] = 0;
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = 0;
    return n > 0;
}

// 经 alidns DoH JSON（走系统 TLS，境内可达）刷新 crypto.cloudflare.com 的 ECH 配置。
bool fetchEclFromDoh(std::string& out) {
    CurlHttpClient http;
    HttpRequest req;
    req.url = kDohUrl;
    req.headers = {{"accept", "application/dns-json"}};
    req.timeoutSec = 6;
    const HttpResponse resp = http.send(req);
    if (!resp.ok() || resp.statusCode != 200) return false;
    // data 字段内嵌 ech="..."（JSON 中引号转义为 \"）
    static const std::string kKey = "ech=\\\"";
    static const std::string kEnd = "\\\"";
    const size_t p = resp.body.find(kKey);
    if (p == std::string::npos) return false;
    const size_t start = p + kKey.size();
    const size_t q = resp.body.find(kEnd, start);
    if (q == std::string::npos || q <= start || q - start > 4096) return false;
    out = resp.body.substr(start, q - start);
    return !out.empty();
}

void ensureInit() {
    if (g_init) return;
    g_init = true;
    nx_random_init();
    // ECL 来源优先级：sdmc 覆盖 → DoH 刷新 → 内置默认
    char line[4096] = {};
    std::vector<uint8_t> ecl;
    if (readFileLine(kEclOverridePath, line, sizeof line) && b64Decode(line, ecl)) {
        g_eclSource = "sdmc";
    } else if (std::string b64; fetchEclFromDoh(b64) && b64Decode(b64.c_str(), ecl)) {
        g_eclSource = "doh";
    } else {
        g_eclSource = "builtin";
    }
    if (ecl.empty()) b64Decode(kDefaultEclB64, ecl);
    g_ecl = std::move(ecl);
    // 证书校验：romfs 自带 CA bundle（与 curl 路径的 CAINFO 同源）。加载失败退回不校验。
    FILE* ca = std::fopen(kCaPath, "rb");
    if (ca) {
        std::fclose(ca);
        g_caLoaded = true;
    }
}

// ---- 超时：select() 实现（不用 SO_*TIMEO，见文件头注释） ----
double nowSec() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

struct ConnState {
    int fd = -1;
    double deadline = 0;  // 单调钟绝对秒
};

int remainingMs(const ConnState& s) {
    const double r = s.deadline - nowSec();
    return r > 0 ? (int)(r * 1000) : 0;
}

bool waitFd(int fd, bool write, int ms) {
    if (ms <= 0) return false;
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    timeval tv{ms / 1000, (ms % 1000) * 1000};
    const int rc = select(fd + 1, write ? nullptr : &fds, write ? &fds : nullptr, nullptr, &tv);
    return rc > 0;
}

// ---- 自定义 BIO：libnx BSD socket（send/recv），超时走 select ----
BIO_METHOD* gBioMeth = nullptr;

int bioWrite(BIO* b, const char* in, int len) {
    auto* s = (ConnState*)BIO_get_data(b);
    const int ms = remainingMs(*s);
    BIO_clear_retry_flags(b);
    if (ms <= 0 || !waitFd(s->fd, true, ms)) return -1;
    const ssize_t n = send(s->fd, in, (size_t)len, 0);
    if (n < 0) {
        if (errno == EINTR) BIO_set_retry_write(b);
        return -1;
    }
    return (int)n;
}

int bioRead(BIO* b, char* out, int len) {
    auto* s = (ConnState*)BIO_get_data(b);
    const int ms = remainingMs(*s);
    BIO_clear_retry_flags(b);
    if (ms <= 0 || !waitFd(s->fd, false, ms)) return -1;  // 超时 = 硬错误，由上层换路由
    const ssize_t n = recv(s->fd, out, (size_t)len, 0);
    if (n < 0) {
        if (errno == EINTR) BIO_set_retry_read(b);
        return -1;
    }
    return (int)n;  // 0 = 对端关闭
}

long bioCtrl(BIO* b, int cmd, long arg, void* ptr) {
    switch (cmd) {
        case BIO_CTRL_FLUSH:
        case BIO_CTRL_PUSH:
        case BIO_CTRL_POP:
            return 1;
        case BIO_CTRL_GET_CLOSE:
            return (long)BIO_get_shutdown(b);
        case BIO_CTRL_SET_CLOSE:
            BIO_set_shutdown(b, (int)arg);
            return 1;
        case BIO_CTRL_PENDING:
            return 0;
        default:
            return 0;
    }
}

BIO_METHOD* nxBioMethod() {
    if (!gBioMeth) {
        const int idx = BIO_get_new_index();
        gBioMeth = BIO_meth_new(idx | BIO_TYPE_SOURCE_SINK, "nxsocket");
        BIO_meth_set_write(gBioMeth, bioWrite);
        BIO_meth_set_read(gBioMeth, bioRead);
        BIO_meth_set_ctrl(gBioMeth, bioCtrl);
    }
    return gBioMeth;
}

// ---- TCP：非阻塞 connect + select 超时（fcntl 失败时自然退化为阻塞 connect） ----
int tcpConnect(const char* ip, uint16_t port, int timeoutMs, std::string& err) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        err = "socket errno=" + std::to_string(errno);
        return -1;
    }
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &a.sin_addr) != 1) {
        err = "bad ip";
        close(fd);
        return -1;
    }
    int rc = connect(fd, (sockaddr*)&a, sizeof a);
    if (rc != 0 && (errno == EINPROGRESS || errno == EWOULDBLOCK)) {
        if (!waitFd(fd, true, timeoutMs)) {
            err = "connect timeout";
            close(fd);
            return -1;
        }
        int soerr = 0;
        socklen_t sl = sizeof soerr;
        // optval 为 4 字节 int —— Eden bsd GetSockOpt 断言口径（阶段 1 报告 §3.5）
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl) == 0) rc = -soerr;
    }
    if (rc != 0) {
        err = "connect errno=" + std::to_string(rc != 0 ? -rc : errno);
        close(fd);
        return -1;
    }
    if (flags >= 0) fcntl(fd, F_SETFL, flags);  // 恢复阻塞
    return fd;
}

std::string sslErrString() {
    std::string out;
    uint32_t e;
    while ((e = ERR_get_error()) != 0) {
        char buf[256];
        ERR_error_string_n(e, buf, sizeof buf);
        if (!out.empty()) out += " | ";
        out += buf;
    }
    if (out.empty()) out = "(no ssl error)";
    return out;
}

std::string dechunk(const std::string& in) {
    if (in.empty()) return in;
    std::string out;
    out.reserve(in.size());
    size_t i = 0;
    while (i < in.size()) {
        const size_t eol = in.find("\r\n", i);
        if (eol == std::string::npos) break;
        const long sz = std::strtol(in.c_str() + i, nullptr, 16);
        if (sz <= 0) break;  // 最后一块（0）或解析失败
        i = eol + 2;
        if (i + (size_t)sz > in.size()) break;
        out.append(in, i, (size_t)sz);
        i += (size_t)sz + 2;  // 跳过数据 + CRLF
    }
    return out.empty() ? in : out;
}

bool parseResponse(const std::string& raw, EchClient::Response& r) {
    const size_t p = raw.find("\r\n\r\n");
    if (p == std::string::npos) {
        r.error = "malformed http response";
        return false;
    }
    const std::string head = raw.substr(0, p);
    std::string body = raw.substr(p + 4);
    const size_t sp = head.find(' ');
    if (sp == std::string::npos || head.rfind("HTTP/", 0) != 0) {
        r.error = "bad status line";
        return false;
    }
    r.statusCode = std::atoi(head.c_str() + sp + 1);
    if (head.find("hunked") != std::string::npos) body = dechunk(body);  // Transfer-Encoding: chunked
    r.body = std::move(body);
    return true;
}

// 单次尝试：连接 ip、ECH 握手、发送请求、读响应。失败时填 r.error。
bool requestOnce(const char* ip, const std::string& method, const std::string& host,
                 const std::string& path, const std::string& body,
                 const std::vector<std::pair<std::string, std::string>>& headers, int timeoutSec,
                 EchClient::Response& r) {
    ConnState st;
    st.deadline = nowSec() + timeoutSec;
    std::string err;
    st.fd = tcpConnect(ip, 443, timeoutSec * 1000, err);
    if (st.fd < 0) {
        r.error = "tcp " + std::string(ip) + ": " + err;
        return false;
    }
    SSL_CTX* ctx = SSL_CTX_new(TLS_method());
    if (!ctx) {
        r.error = "SSL_CTX_new failed";
        close(st.fd);
        return false;
    }
    // 指纹与 PC 参照一致：不设 min_proto_version（supported_versions 报 1.2/1.3）+ ALPN http/1.1
    SSL_CTX_set_alpn_protos(ctx, (const uint8_t*)"\x08http/1.1", 9);
    if (g_caLoaded && SSL_CTX_load_verify_locations(ctx, kCaPath, nullptr) == 1) {
        SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
    } else {
        // 与现有 curl_http（VERIFYPEER=0）口径一致；阶段 1 报告 §5.2
        SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, nullptr);
    }
    SSL* ssl = SSL_new(ctx);
    if (!ssl) {
        r.error = "SSL_new failed";
        SSL_CTX_free(ctx);
        close(st.fd);
        return false;
    }
    SSL_set_tlsext_host_name(ssl, host.c_str());
    if (g_caLoaded) SSL_set1_host(ssl, host.c_str());  // 主机名校验（ECH 被拒时内置校验器自动换公钥名）
    SSL_set1_ech_config_list(ssl, g_ecl.data(), g_ecl.size());
    BIO* bio = BIO_new(nxBioMethod());
    if (!bio) {
        r.error = "BIO_new failed";
        SSL_free(ssl);
        SSL_CTX_free(ctx);
        close(st.fd);
        return false;
    }
    BIO_set_data(bio, &st);
    BIO_set_init(bio, 1);
    SSL_set_bio(ssl, bio, bio);

    bool ok = false;
    do {
        if (SSL_connect(ssl) != 1) {
            const std::string es = sslErrString();
            r.error = "ssl_connect ip=" + std::string(ip) + " " + es +
                      (es.find("ECH_REJECTED") != std::string::npos ? " [ech rejected]" : "");
            break;
        }
        r.echAccepted = SSL_ech_accepted(ssl) == 1;
        if (!r.echAccepted) {
            r.error = "ech not accepted (cleartext fallback)";
            break;
        }
        std::string req = method + " " + path + " HTTP/1.1\r\nHost: " + host +
                          "\r\nConnection: close\r\n";
        bool hasUserAgent = false;
        bool hasAccept = false;
        bool hasContentType = false;
        for (const auto& [k, v] : headers) {
            std::string lower = k;
            for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (lower == "host" || lower == "connection" || lower == "content-length") continue;
            if (lower == "user-agent") hasUserAgent = true;
            if (lower == "accept") hasAccept = true;
            if (lower == "content-type") hasContentType = true;
            req += k + ": " + v + "\r\n";
        }
        if (!hasUserAgent) req += "User-Agent: KazumiNX/0.4 (Nintendo Switch)\r\n";
        if (!hasAccept) req += "Accept: */*\r\n";
        if (method == "POST") {
            if (!hasContentType) req += "Content-Type: application/json\r\n";
            req += "Content-Length: " + std::to_string(body.size()) + "\r\n";
        }
        req += "\r\n";
        if (method != "GET") req += body;
        size_t off = 0;
        bool writeOk = true;
        while (off < req.size()) {
            const int n = SSL_write(ssl, req.data() + off, (int)(req.size() - off));
            if (n <= 0) {
                r.error = "ssl_write: " + sslErrString();
                writeOk = false;
                break;
            }
            off += (size_t)n;
        }
        if (!writeOk) break;
        std::string raw;
        char buf[8192];
        while (raw.size() < 4u * 1024 * 1024) {
            const int n = SSL_read(ssl, buf, sizeof buf);
            if (n > 0) {
                raw.append(buf, (size_t)n);
                continue;
            }
            const int e = SSL_get_error(ssl, n);
            // Connection: close —— close_notify 或直接断开都视为响应结束
            if (e == SSL_ERROR_ZERO_RETURN || e == SSL_ERROR_SYSCALL || e == SSL_ERROR_SSL) break;
            r.error = "ssl_read: " + sslErrString();
            writeOk = false;
            break;
        }
        if (!writeOk) break;
        if (raw.empty()) {
            r.error = "empty response";
            break;
        }
        if (!parseResponse(raw, r)) break;
        r.ok = r.statusCode == 200;
        if (!r.ok) r.error = "http " + std::to_string(r.statusCode);
        ok = true;  // 完整收到响应（无论 200 与否），不再换 IP
    } while (false);

    SSL_free(ssl);  // 释放 BIO；fd 自管
    SSL_CTX_free(ctx);
    close(st.fd);
    return ok;
}

}  // namespace

bool EchClient::eligibleHost(const std::string& url) {
    return url.find("lain.bgm.tv/") != std::string::npos ||
           url.find("api.bgm.tv/") != std::string::npos ||
           url.find("next.bgm.tv/") != std::string::npos;
}

EchClient::Response EchClient::request(
    const std::string& method, const std::string& url,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::string& body, int timeoutSec) {
    Response r;
    if (!eligibleHost(url)) {
        r.error = "host not ech-eligible";
        return r;
    }
    // BoringSSL is built with the single-thread macro; ImageLoader and search
    // both use this transport, so serialize every request.
    static std::mutex echMutex;
    std::lock_guard<std::mutex> lock(echMutex);
    ensureInit();
    if (g_ecl.empty()) {
        r.error = "no ECH config available";
        return r;
    }
    std::string rest;
    if (url.rfind("https://", 0) == 0) {
        rest = url.substr(8);
    } else if (url.rfind("http://", 0) == 0) {
        rest = url.substr(7);
    } else if (url.rfind("//", 0) == 0) {
        rest = url.substr(2);
    } else {
        r.error = "not an http url";
        return r;
    }
    const size_t slash = rest.find('/');
    if (slash == std::string::npos) {
        r.error = "no path in url";
        return r;
    }
    const std::string host = rest.substr(0, slash);
    const std::string path = rest.substr(slash);
    if (host.find(':') != std::string::npos) {
        r.error = "non-default port unsupported";
        return r;
    }

    const int budget = timeoutSec > 0 ? timeoutSec : 12;
    const std::string upperMethod = [&]() {
        std::string m = method.empty() ? "GET" : method;
        for (char& c : m) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return m;
    }();
    const char* ips[2] = {kCfIp1, kCfIp2};
    for (const char* ip : ips) {
        // 每个 IP 一半预算，避免双 IP 连续超时翻倍
        const int per = budget / 2 + (budget % 2);
        if (requestOnce(ip, upperMethod, host, path, body, headers, per, r)) return r;
        r.ok = false;
        r.statusCode = 0;
        r.body.clear();
    }
    return r;
}

EchClient::Response EchClient::get(
    const std::string& url, const std::vector<std::pair<std::string, std::string>>& headers,
    int timeoutSec) {
    return request("GET", url, headers, {}, timeoutSec);
}

}  // namespace kazumi

#else

// ---- 宿主构建占位（宿主不编译 image_loader，仅保证头文件可独立解析） ----
namespace kazumi {

bool EchClient::eligibleHost(const std::string& url) {
    (void)url;
    return false;
}

EchClient::Response EchClient::request(
    const std::string& method, const std::string& url,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const std::string& body, int timeoutSec) {
    (void)method;
    (void)url;
    (void)headers;
    (void)body;
    (void)timeoutSec;
    Response r;
    r.error = "ech unsupported on host";
    return r;
}

EchClient::Response EchClient::get(
    const std::string& url, const std::vector<std::pair<std::string, std::string>>& headers,
    int timeoutSec) {
    return request("GET", url, headers, {}, timeoutSec);
}

}  // namespace kazumi

#endif
