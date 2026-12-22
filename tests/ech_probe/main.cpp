// ECH 阶段1 探针：BoringSSL(libnx) ECH 握手 + 封面下载验证。
//
// 依据 docs/boringssl-switch-research.md 阶段1：
//   - BoringSSL 用单线程宏 + -fPIC 构建（build-nx-st；ImageLoader 单工作线程模型）
//   - 自定义 BIO 接 libnx BSD socket（send/recv；BIO_s_socket 走 read/write，devkitPro 支持度未知，不用）
//   - 钉死 Cloudflare IP（lain.bgm.tv DNS 被污染，绝不能走递归解析）
//   - ECL：sdmc:/switch/KazumiNX/ech.txt（可热更）→ 内置默认（2026-12-14 alidns 实测有效）
//   - 目标重定向：sdmc:/switch/KazumiNX/ech-probe-target.txt（"ip port sni useech"，
//     用于指向 PC 的 ch_dump_server.py 抓 ClientHello 做指纹对比）
//
// 通过标准：日志出现 sni=encrypted（Cloudflare 服务器侧确认 ECH 生效）
// 或封面 200 + JPEG 魔数；明文对照组预期被 GFW RST（证明差异变量是 ECH）。
#include <switch.h>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
int nx_random_init(void);
int nx_random_path(void);
}

namespace {

constexpr const char* kLogPath = "sdmc:/switch/KazumiNX/ech-probe.log";
constexpr const char* kEclOverridePath = "sdmc:/switch/KazumiNX/ech.txt";
constexpr const char* kTargetOverridePath = "sdmc:/switch/KazumiNX/ech-probe-target.txt";

// crypto.cloudflare.com 的 ECHConfigList（public_name=cloudflare-ech.com，CF 全站共享）。
// 2026-12-14 经 alidns DoH JSON (type=65) 取得，PC 端 BoringSSL curl 实测 3/3 通过。
constexpr const char* kDefaultEclB64 =
    "AEX+DQBB0gAgACDbbX8YSHjFQvDCiYS0PNjiZup5EyHosEhjlMZ+gKsuVwAEAAEAAQASY2xvdWRm"
    "bGFyZS1lY2guY29tAAA=";

// lain.bgm.tv DNS 被污染（docs/ech-switch-research.md §1.4），必须钉死 CF Anycast IP
constexpr const char* kCfIp1 = "172.67.134.140";
constexpr const char* kCfIp2 = "104.21.6.61";
constexpr const char* kHost = "lain.bgm.tv";
constexpr const char* kCoverPath = "/r/400/pic/cover/l/17/c7/554779_oPitO.jpg";

// sanity 目标：alidns DoH（境内可达、必然完成 TLS 握手），用于验证
// "Eden bsd 转发 + 自管 TLS" 通路本身是否完好（与 GFW 问题解耦）
constexpr const char* kSanityIp = "223.5.5.5";
constexpr const char* kSanityHost = "dns.alidns.com";
constexpr const char* kSanityPath = "/resolve?name=bilibili.com&type=A";

FILE* gLog = nullptr;

void logf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    std::printf("%s\n", buf);
    std::fflush(stdout);  // console 设备是全缓冲，必须显式冲刷
    if (gLog) {
        std::fprintf(gLog, "%s\n", buf);
        std::fflush(gLog);
    }
}

// ---- base64（手写，避免 EVP_DecodeBlock 填充语义歧义） ----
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

// ---- libnx TCP ----
int tcpConnect(const char* ip, uint16_t port, std::string& err) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        err = "socket() failed errno=" + std::to_string(errno);
        return -1;
    }
    // Eden 的 bsd HLE 断言 SO_*TIMEO optval 必须是 4 字节，Switch timeval 是 16 字节；
    // 实测（2026-12-14 探针日志）设置后所有 recv 立即返回 errno=116 —— Eden 会把
    // socket recv 路径搞坏。开关文件存在时跳过 setsockopt（Eden 诊断用）。
    // 真机上 SO_RCVTIMEO/SO_SNDTIMEO 正常，超时仍建议保留（阶段3 用 select 实现更稳）。
    static const bool kSkipSockOpts = [] {
        FILE* f = std::fopen("sdmc:/switch/KazumiNX/ech-probe-notimeout.txt", "rb");
        if (f) {
            std::fclose(f);
            return true;
        }
        return false;
    }();
    if (kSkipSockOpts) {
        logf("[sock] fd=%d setsockopt skipped (no-timeout flag)", fd);
    } else {
        timeval tv{15, 0};
        const int rcRcv = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        const int rcSnd = setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        logf("[sock] fd=%d rcvtimeo_rc=%d sndtimeo_rc=%d", fd, rcRcv, rcSnd);
    }
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &a.sin_addr) != 1) {
        err = "bad ip literal";
        close(fd);
        return -1;
    }
    if (connect(fd, (sockaddr*)&a, sizeof a) != 0) {
        err = "connect " + std::string(ip) + ":" + std::to_string(port) +
              " failed errno=" + std::to_string(errno);
        close(fd);
        return -1;
    }
    logf("[sock] connected %s:%u", ip, port);
    return fd;
}

// ---- 自定义 BIO：libnx BSD socket（send/recv） ----
BIO_METHOD* gBioMeth = nullptr;

int bioWrite(BIO* b, const char* in, int len) {
    const int fd = (int)(intptr_t)BIO_get_data(b);
    const ssize_t n = send(fd, in, (size_t)len, 0);
    BIO_clear_retry_flags(b);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            BIO_set_retry_write(b);
        } else {
            logf("[bio] write fd=%d n=%zd errno=%d", fd, n, errno);
        }
        return -1;
    }
    return (int)n;
}

int bioRead(BIO* b, char* out, int len) {
    const int fd = (int)(intptr_t)BIO_get_data(b);
    const ssize_t n = recv(fd, out, (size_t)len, 0);
    BIO_clear_retry_flags(b);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            BIO_set_retry_read(b);
        } else {
            logf("[bio] read fd=%d n=%zd errno=%d", fd, n, errno);
        }
        return -1;
    }
    if (n == 0) logf("[bio] read fd=%d EOF", fd);
    return (int)n;  // 0 = 对端关闭（EOF）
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

// ---- TLS ----
struct TlsSession {
    int fd = -1;
    SSL* ssl = nullptr;
    SSL_CTX* ctx = nullptr;
};

std::string sslErrString() {
    std::string out;
    uint32_t e;
    while ((e = ERR_get_error()) != 0) {
        char buf[256];
        ERR_error_string_n(e, buf, sizeof buf);
        if (!out.empty()) out += " | ";
        out += buf;
    }
    if (out.empty()) out = "(no ssl error queued)";
    return out;
}

SSL_CTX* makeCtx() {
    SSL_CTX* ctx = SSL_CTX_new(TLS_method());
    if (!ctx) return nullptr;
    // 与 PC 参照（curl 8.24 + BoringSSL）保持一致的默认指纹：不设 min_proto_version
    // （curl 默认 TLS1.2 起，supported_versions 同时报 1.2/1.3），ALPN 报 http/1.1
    static const uint8_t kAlpn[] = "\x08http/1.1";
    SSL_CTX_set_alpn_protos(ctx, kAlpn, sizeof kAlpn - 1);
    // 阶段1 不做证书链校验（与现有 curl_http VERIFYPEER=0 一致；阶段2 收敛 CA/pin）
    SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, nullptr);
    return ctx;
}

void closeSession(TlsSession& s) {
    if (s.ssl) {
        SSL_free(s.ssl);  // 释放 BIO；fd 由我们自管（NOCLOSE 语义）
        s.ssl = nullptr;
    }
    if (s.ctx) {
        SSL_CTX_free(s.ctx);
        s.ctx = nullptr;
    }
    if (s.fd >= 0) {
        close(s.fd);
        s.fd = -1;
    }
}

bool tlsConnectEx(TlsSession& s, const char* ip, uint16_t port, const char* sni,
                  const std::vector<uint8_t>& ecl, bool useEch, bool useGrease,
                  std::string& err) {
    s.fd = tcpConnect(ip, port, err);
    if (s.fd < 0) return false;
    s.ctx = makeCtx();
    if (!s.ctx) {
        err = "SSL_CTX_new failed: " + sslErrString();
        return false;
    }
    s.ssl = SSL_new(s.ctx);
    if (!s.ssl) {
        err = "SSL_new failed: " + sslErrString();
        return false;
    }
    if (!SSL_set_tlsext_host_name(s.ssl, sni)) {
        err = "SSL_set_tlsext_host_name failed";
        return false;
    }
    if (useEch) {
        if (!SSL_set1_ech_config_list(s.ssl, ecl.data(), ecl.size())) {
            err = "SSL_set1_ech_config_list rejected ECL (malformed?)";
            return false;
        }
    }
    if (useGrease) {
        SSL_set_enable_ech_grease(s.ssl, 1);
    }
    BIO* bio = BIO_new(nxBioMethod());
    if (!bio) {
        err = "BIO_new failed";
        return false;
    }
    BIO_set_data(bio, (void*)(intptr_t)s.fd);
    BIO_set_init(bio, 1);
    SSL_set_bio(s.ssl, bio, bio);
    if (SSL_connect(s.ssl) != 1) {
        const int e = SSL_get_error(s.ssl, -1);
        err = "SSL_connect failed ssl_err=" + std::to_string(e) + " errno=" +
              std::to_string(errno) + " (" + sslErrString() + ")";
        return false;
    }
    return true;
}

bool tlsConnect(TlsSession& s, const char* ip, const char* sni,
                const std::vector<uint8_t>& ecl, bool useEch, std::string& err) {
    return tlsConnectEx(s, ip, 443, sni, ecl, useEch, false, err);
}

bool httpsGet(SSL* ssl, const char* host, const char* path, std::string& resp,
              std::string& err) {
    const std::string req = std::string("GET ") + path + " HTTP/1.1\r\nHost: " + host +
                            "\r\nUser-Agent: KazumiNX-ech-probe/0.1\r\n"
                            "Accept: */*\r\n"
                            "Connection: close\r\n\r\n";
    size_t off = 0;
    while (off < req.size()) {
        const int n = SSL_write(ssl, req.data() + off, (int)(req.size() - off));
        if (n <= 0) {
            err = "SSL_write failed: " + sslErrString();
            return false;
        }
        off += (size_t)n;
    }
    resp.clear();
    char buf[8192];
    while (resp.size() < 4u * 1024 * 1024) {
        const int n = SSL_read(ssl, buf, sizeof buf);
        if (n > 0) {
            resp.append(buf, (size_t)n);
            continue;
        }
        const int e = SSL_get_error(ssl, n);
        // Connection: close —— close_notify（ZERO_RETURN）或直接断开（SYSCALL/SSL）都算响应结束
        if (e == SSL_ERROR_ZERO_RETURN || e == SSL_ERROR_SYSCALL || e == SSL_ERROR_SSL) break;
        err = "SSL_read unexpected error " + std::to_string(e) + ": " + sslErrString();
        return false;
    }
    if (resp.empty()) {
        err = "empty response: " + sslErrString();
        return false;
    }
    return true;
}

std::string httpBody(const std::string& resp) {
    const size_t p = resp.find("\r\n\r\n");
    return p == std::string::npos ? resp : resp.substr(p + 4);
}

// ---- 测试项 ----
struct TestOut {
    bool pass = false;
    std::string detail;
};

TestOut testEntropy() {
    TestOut t;
    uint8_t a[16] = {};
    uint8_t b[16] = {};
    if (getentropy(a, sizeof a) != 0 || getentropy(b, sizeof b) != 0) {
        t.detail = "getentropy returned -1";
        return t;
    }
    bool nonzero = false;
    for (uint8_t v : a) nonzero |= v != 0;
    const bool differ = std::memcmp(a, b, sizeof a) != 0;
    char hex[48];
    for (int i = 0; i < 8; ++i) snprintf(hex + i * 2, 3, "%02x", a[i]);
    t.pass = nonzero && differ;
    t.detail = std::string("a=") + hex + (differ ? " two-calls-differ" : " TWO-CALLS-EQUAL") +
               (nonzero ? "" : " ALL-ZERO") + " rng_path=" + std::to_string(nx_random_path());
    return t;
}

// sanity：完整 TLS1.x 握手 + HTTP 交换（境内可达服务器，与 GFW/ECH 无关）
TestOut testSanityTls() {
    TestOut t;
    TlsSession s;
    std::string err;
    if (!tlsConnect(s, kSanityIp, kSanityHost, {}, false, err)) {
        t.detail = "connect: " + err;
        return t;
    }
    logf("[tls] sanity version=%s cipher=%s", SSL_get_version(s.ssl),
         SSL_get_current_cipher(s.ssl) ? SSL_CIPHER_get_name(SSL_get_current_cipher(s.ssl)) : "?");
    std::string resp;
    if (!httpsGet(s.ssl, kSanityHost, kSanityPath, resp, err)) {
        t.detail = "http: " + err;
        closeSession(s);
        return t;
    }
    const size_t statusEnd = resp.find("\r\n");
    t.detail = resp.substr(0, statusEnd == std::string::npos ? 32 : statusEnd) + " resp=" +
               std::to_string(resp.size()) + "B";
    t.pass = resp.find(" 200 ") != std::string::npos;
    closeSession(s);
    return t;
}

// 裸 TCP HTTP（无 TLS）：隔离「bsd send/recv 传输层」与「TLS 握手层」
TestOut testRawHttp() {
    TestOut t;
    std::string err;
    const int fd = tcpConnect(kSanityIp, 80, err);
    if (fd < 0) {
        t.detail = "tcp: " + err;
        return t;
    }
    const char* req = "GET / HTTP/1.0\r\nHost: dns.alidns.com\r\nUser-Agent: probe\r\n\r\n";
    const ssize_t sn = send(fd, req, std::strlen(req), 0);
    logf("[raw] send n=%zd errno=%d", sn, errno);
    if (sn < 0) {
        t.detail = "send failed errno=" + std::to_string(errno);
        close(fd);
        return t;
    }
    char buf[1024] = {};
    const ssize_t rn = recv(fd, buf, sizeof buf - 1, 0);
    logf("[raw] recv n=%zd errno=%d", rn, errno);
    if (rn < 0) {
        t.detail = "recv failed errno=" + std::to_string(errno);
        close(fd);
        return t;
    }
    t.detail = "recv " + std::to_string(rn) + "B: " + std::string(buf, rn < 60 ? rn : 60);
    t.pass = rn > 0 && std::strstr(buf, "HTTP/") == buf;
    close(fd);
    return t;
}

TestOut testEchTrace(const char* ip, const char* host, const char* path,
                     const std::vector<uint8_t>& ecl, bool useEch, bool useGrease) {
    TestOut t;
    TlsSession s;
    std::string err;
    if (!tlsConnectEx(s, ip, 443, host, ecl, useEch, useGrease, err)) {
        t.detail = "connect: " + err;
        return t;
    }
    logf("[tls] %s@%s version=%s cipher=%s ech_accepted=%d", host, ip,
         SSL_get_version(s.ssl),
         SSL_get_current_cipher(s.ssl) ? SSL_CIPHER_get_name(SSL_get_current_cipher(s.ssl)) : "?",
         SSL_ech_accepted(s.ssl));
    std::string resp;
    if (!httpsGet(s.ssl, host, path, resp, err)) {
        t.detail = "http: " + err;
        closeSession(s);
        return t;
    }
    const size_t statusEnd = resp.find("\r\n");
    t.detail = resp.substr(0, statusEnd == std::string::npos ? 32 : statusEnd);
    if (useEch) {
        const bool encrypted = resp.find("sni=encrypted") != std::string::npos;
        t.detail += encrypted ? " [sni=encrypted]" : " [sni NOT encrypted]";
        t.pass = encrypted && SSL_ech_accepted(s.ssl);
    } else {
        t.pass = resp.find(" 200 ") != std::string::npos;
    }
    closeSession(s);
    return t;
}

TestOut testEchCover(const char* ip, const std::vector<uint8_t>& ecl) {
    TestOut t;
    TlsSession s;
    std::string err;
    if (!tlsConnect(s, ip, kHost, ecl, true, err)) {
        t.detail = "connect: " + err;
        return t;
    }
    logf("[tls] cover version=%s ech_accepted=%d", SSL_get_version(s.ssl),
         SSL_ech_accepted(s.ssl));
    std::string resp;
    if (!httpsGet(s.ssl, kHost, kCoverPath, resp, err)) {
        t.detail = "http: " + err;
        closeSession(s);
        return t;
    }
    const std::string body = httpBody(resp);
    const bool jpeg = body.size() >= 3 && (uint8_t)body[0] == 0xFF &&
                      (uint8_t)body[1] == 0xD8 && (uint8_t)body[2] == 0xFF;
    const size_t magic = resp.find("\xff\xd8\xff");  // chunked 容错：全缓冲内找
    t.detail = "resp=" + std::to_string(resp.size()) + "B body=" +
               std::to_string(body.size()) + "B jpeg_magic=" + (jpeg ? "yes" : "no");
    t.pass = (jpeg || magic != std::string::npos) && SSL_ech_accepted(s.ssl);
    closeSession(s);
    return t;
}

TestOut testPlainControl(const char* ip) {
    // 预期：GFW 对明文 SNI lain.bgm.tv → CF IP 直接 RST，SSL_connect 失败。
    // "通过" = 失败符合预期（证明探针上的差异变量确实是 ECH）。
    TestOut t;
    TlsSession s;
    std::string err;
    if (tlsConnect(s, ip, kHost, {}, false, err)) {
        t.detail = "UNEXPECTED: plain-SNI handshake succeeded (GFW behavior changed?)";
        closeSession(s);
        return t;
    }
    t.pass = true;
    t.detail = "expected failure (GFW plain block active): " + err;
    return t;
}

// 指纹抓取：向 PC 的 ch_dump_server.py 发起一次握手（服务器收到 ClientHello 即断开，
// SSL_connect 失败是预期；证据在 PC 侧解析输出）
TestOut testFpCapture(const char* ip, uint16_t port, const char* sni,
                      const std::vector<uint8_t>& ecl, bool useEch) {
    TestOut t;
    TlsSession s;
    std::string err;
    if (tlsConnectEx(s, ip, port, sni, ecl, useEch, false, err)) {
        t.detail = "unexpected full handshake with dump server";
        closeSession(s);
        return t;
    }
    // 只要 TCP 连上且 ClientHello 已发出（失败发生在 SSL 阶段而非 TCP 阶段）即算送达
    t.pass = err.find("SSL_connect") != std::string::npos;
    t.detail = t.pass ? "client hello delivered to dump server (" + err + ")" : ("tcp: " + err);
    return t;
}

// ECH GREASE 诊断：不带真实 ECL，只发 GREASE ECH 扩展 —— 判定 GFW 是否对
// Switch 形态的「ECH 扩展本身」触发封锁
TestOut testEchGrease(const char* ip) {
    TestOut t;
    TlsSession s;
    std::string err;
    if (!tlsConnectEx(s, ip, 443, kHost, {}, false, true, err)) {
        t.detail = "blocked during handshake: " + err;
        return t;
    }
    logf("[tls] grease ech_accepted=%d version=%s", SSL_ech_accepted(s.ssl),
         SSL_get_version(s.ssl));
    std::string resp;
    if (!httpsGet(s.ssl, kHost, "/cdn-cgi/trace", resp, err)) {
        t.detail = "http: " + err;
        closeSession(s);
        return t;
    }
    const bool encrypted = resp.find("sni=encrypted") != std::string::npos;
    t.detail = resp.substr(0, 32) + (encrypted ? " [sni=encrypted]" : " [sni not encrypted]");
    t.pass = !encrypted;  // GREASE 不应被服务器接受为真实 ECH
    closeSession(s);
    return t;
}

bool loadEcl(std::vector<uint8_t>& ecl, std::string& source) {
    char line[4096] = {};
    FILE* f = std::fopen(kEclOverridePath, "rb");
    if (f) {
        size_t n = std::fread(line, 1, sizeof line - 1, f);
        std::fclose(f);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' '))
            line[--n] = 0;
        if (n > 0 && b64Decode(line, ecl)) {
            source = kEclOverridePath;
            return true;
        }
    }
    source = "builtin-default";
    return b64Decode(kDefaultEclB64, ecl);
}

// 目标重定向（指纹抓取用）：首行 "ip port sni useech"
struct FpTarget {
    std::string ip;
    uint16_t port = 0;
    std::string sni;
    bool useEch = false;
    bool valid = false;
};

FpTarget loadFpTarget() {
    FpTarget t;
    FILE* f = std::fopen(kTargetOverridePath, "rb");
    if (!f) return t;
    char line[512] = {};
    size_t n = std::fread(line, 1, sizeof line - 1, f);
    std::fclose(f);
    line[n] = 0;
    char ip[64] = {};
    char sni[256] = {};
    int port = 0;
    int ech = 0;
    if (sscanf(line, "%63s %d %255s %d", ip, &port, sni, &ech) == 4 && port > 0 &&
        port < 65536) {
        t.ip = ip;
        t.port = (uint16_t)port;
        t.sni = sni;
        t.useEch = ech != 0;
        t.valid = true;
    }
    return t;
}

}  // namespace

int main() {
    consoleInit(NULL);
    // 与 borealis 一致：禁止失焦挂起（Eden CLI 无焦点概念，默认模式会冻结 applet 线程）
    appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeAny(&pad);

    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/KazumiNX", 0777);
    gLog = std::fopen(kLogPath, "w");

    logf("=== KazumiNX ECH probe (stage 1) ===");
    logf("appletType=%d", (int)appletGetAppletType());

    const Result sockRc = socketInitializeDefault();
    logf("socketInitializeDefault: 0x%x", sockRc);
    logf("RNG path: %d (1=spl 2=csrng 3=env-fallback)", nx_random_init());

    std::vector<uint8_t> ecl;
    std::string eclSrc;
    if (!loadEcl(ecl, eclSrc)) {
        logf("FATAL: ECL decode failed");
    } else {
        logf("ECL: %zu bytes from %s", ecl.size(), eclSrc.c_str());
    }

    int passCount = 0;
    int totalCount = 0;
    const auto report = [&](const char* name, const TestOut& t) {
        ++totalCount;
        if (t.pass) ++passCount;
        logf("[%s] %s: %s", t.pass ? "PASS" : "FAIL", name, t.detail.c_str());
    };

    report("entropy", testEntropy());
    report("raw-http", testRawHttp());
    report("sanity-alidns", testSanityTls());

    // A. ECH + /cdn-cgi/trace（主 IP 失败自动换备 IP）
    {
        TestOut t = testEchTrace(kCfIp1, kHost, "/cdn-cgi/trace", ecl, true, false);
        if (!t.pass) {
            logf("[info] primary ip %s failed, retrying backup", kCfIp1);
            TestOut t2 = testEchTrace(kCfIp2, kHost, "/cdn-cgi/trace", ecl, true, false);
            t2.detail += std::string(" (ip=") + kCfIp2 + ")";
            t = t2;
        } else {
            t.detail += std::string(" (ip=") + kCfIp1 + ")";
        }
        report("ech-trace-lain", t);
    }

    // B. ECH + 封面下载（最终业务形态）
    report("ech-cover-lain", testEchCover(kCfIp1, ecl));

    // C. 明文对照（预期被 GFW RST）
    report("plain-control", testPlainControl(kCfIp1));

    // D. ECH + wsrv.nl（第二条 CF 图床路由，共享同一 ECL）
    {
        TestOut t = testEchTrace(kCfIp1, "wsrv.nl", "/cdn-cgi/trace", ecl, true, false);
        t.detail += " (host=wsrv.nl)";
        report("ech-trace-wsrv", t);
    }

    // E. ECH GREASE 诊断（判定 GFW 是否封「Switch 形态的 ECH 扩展本身」）
    report("ech-grease", testEchGrease(kCfIp1));

    // F. 指纹抓取重定向（存在 ech-probe-target.txt 时向 PC dump 服务器发一次握手）
    if (const FpTarget fp = loadFpTarget(); fp.valid) {
        logf("[fp] target %s:%u sni=%s ech=%d", fp.ip.c_str(), fp.port, fp.sni.c_str(),
             fp.useEch ? 1 : 0);
        report("fp-capture",
               testFpCapture(fp.ip.c_str(), fp.port, fp.sni.c_str(), ecl, fp.useEch));
    } else {
        logf("[fp] no target override file, skipping fp-capture");
    }

    logf("=== summary: %d/%d PASS ===", passCount, totalCount);
    logf("PROBE DONE");
    logf("wait-loop enter (press A to exit)");

    // Eden 自动化依赖日志标记，不依赖退出；真机按 A 退出；30s 后自动退出兜底
    u64 waitMs = 0;
    while (appletMainLoop() && waitMs < 30000) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_A) break;
        svcSleepThread(16 * 1000 * 1000);
        waitMs += 16;
    }
    logf("probe exit after %llums", waitMs);

    if (gLog) std::fclose(gLog);
    consoleExit(NULL);
    return 0;
}
