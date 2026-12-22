// ECH-only HTTPS 下载器（BoringSSL，Switch 专用）。
//
// 用途：图片加速 ECH 档的传输层 —— 对 CF 托管的 bgm 图床路由（lain.bgm.tv / api.bgm.tv）
// 以 ECH ClientHello 直连钉死的 Cloudflare IP，绕过 GFW 对明文 SNI 的阻断。
// 依据与实测：docs/boringssl-switch-research.md 阶段 1 报告（Eden 8/9 PASS，sni=encrypted）。
//
// 约束：
// - 仅 ImageLoader 单工作线程调用（BoringSSL 以 OPENSSL_NO_THREADS_CORRUPT_... 单线程宏
//   构建，与库同口径；见 build-nx-st）。
// - 超时用 select() 实现（不用 SO_*TIMEO：Eden bsd HLE 对非 4 字节 optval 会破坏 recv，
//   见阶段 1 报告 §3.5；select 与主应用 curl 路径一致，两平台通用）。
// - fixture 构建编译为离线桩（KAZUMINX_FIXTURES），保证回放确定性。
#pragma once

#include <string>
#include <vector>

namespace kazumi {

class EchClient {
public:
    struct Response {
        bool ok = false;
        int statusCode = 0;
        bool echAccepted = false;
        std::string body;  // 已按 Transfer-Encoding: chunked 解包的响应体
        std::string error;  // 失败原因（含 ip/errno/ssl_err 等一行摘要）
    };

    // GET https://host/path。headers 为额外请求头（如 Referer）。
    static Response get(const std::string& url,
                        const std::vector<std::pair<std::string, std::string>>& headers,
                        int timeoutSec);

    // Generic request for Bangumi public API hosts (GET/POST). Same pinned-IP
    // BoringSSL ECH transport; serialized internally (single-thread BoringSSL).
    static Response request(const std::string& method, const std::string& url,
                            const std::vector<std::pair<std::string, std::string>>& headers,
                            const std::string& body, int timeoutSec);

    // 该 URL 是否走 ECH 传输（仅 CF 托管 bgm 路由；i0.wp.com 无 ECH 配置不适用）
    static bool eligibleHost(const std::string& url);
};

}  // namespace kazumi
