# 搜索真机仍超时：对照官方 Kazumi 改用 ECH POST（2026-12-20 第四轮）

## 官方 Kazumi 怎么做

源码：`reference/Kazumi/lib/request/clients/bangumi_client.dart`、`lib/request/core/ech_transport.dart`、`lib/request/core/ech_adapter.dart`、`lib/services/network/bangumi_acceleration.dart`。

1. 官方对 Bangumi 公共 API 主机（`api.bgm.tv`、`next.bgm.tv`）有独立开关 `BangumiAcceleration`：`direct` / `ech` / `mirror`，描述里 `mirror` 为默认。
2. 走 **ECH 档**时，Dio 给请求加 `extra: {'ech': true}`；`EchAdapter` 调 `EchTransport.lease(uri)`，使用 **BoringSSL ECH**（不是系统 TLS），并把**任意 HTTP 方法（包括 POST 搜索）与请求体**通过 `_EchRequest` 发送。
3. `EchTransport` 把 `api.bgm.tv`、`next.bgm.tv`、`lain.bgm.tv`、`gh-proxy.org` 列入 ECH 主机白名单；用 alidns DoH + `crypto.cloudflare.com` 的共享 ECHConfig，并钉死 Cloudflare IP `172.67.134.140 / 104.21.6.61 / 172.67.73.67`。
4. 走 **mirror 档**时，对 `POST /v0/search/subjects` 等受保护路径会改写到 `https://api.kazumi.fyi` 并用 `X-AppId/X-Timestamp/X-Signature` 签名；这些凭证由官方 CI 用 `--dart-define=KAZUMI_APPID/KAZUMI_KEY` 注入，开源仓库中为空，我们也没有这些私有凭证。
5. 所以官方在本机网络下能搜到，靠的不是可达的网页 HTML，而是 **ECH 的 api.bgm.tv**（或带官方凭证的 mirror）。我们上一轮把 HTML 搜索当主路径，真机上 `bgm.tv` 同样连不上，因此仍然超时。

## 本次修复

- `src/core/ech_client.hpp/.cpp`：把只支持图片 GET 的 ECH 下载器扩展为通用 `EchClient::request(method, url, headers, body, timeoutSec)`：
  - 正确发送 `GET/POST`、`Content-Type`、`Content-Length` 与请求体；
  - ECH 主机白名单加 `next.bgm.tv`；
  - 因 BoringSSL 以单线程宏构建，给所有 ECH 请求加静态 `std::mutex`，串行 ImageLoader 与搜索共用（此前只有 ImageLoader 一个调用方）。
- 新增 `src/core/ech_http_client.hpp/.cpp`（`EchHttpClient : IHttpClient`）：
  - 对 `api.bgm.tv` / `next.bgm.tv` 先走 BoringSSL ECH；
  - 非白名单主机或 ECH 传输失败回退 `CurlHttpClient`（`proxy.txt`/直连仍可用）；
  - 返回真实 HTTP 状态，便于上层回退 HTML。
- `src/pages/main_activity.cpp::performSearch` 改用 `EchHttpClient`（原来用 `CurlHttpClient`）。
- `BangumiApi::searchSubjects` 改回**官方 API POST 优先**（经 `EchHttpClient` 即 ECH），只有官方失败才回退 bgm.tv/bangumi.tv HTML；HTML 解析保留。官方 API 超时预算 14s（ECH 两 IP 分摊），不再用旧的 6s。
- 新增诊断日志：`EchHttpClient POST https://api.bgm.tv/... -> HTTP 200 bytes=… ech_accepted=1` 与 `Bangumi search '…' ok: N items`。

## 验证

- 主机单测通过（官方 API 成功路径 + API 失败时 HTML 回退顺序均覆盖）。
- Switch 交叉编译成功：`build-switch/KazumiNX.nro` 29,728,957 B，SHA-256 `39F8ABCBFB320169A56130F0482527631417090BDBAFFCB94E4E5C22355782A6`。
- **Eden 真网启动实测**（release 包 + `start_search.txt` 自动进入搜索；测试后已删除该文件）：`build-logs/ech-search-live/last-run.log`
  ```
  EchHttpClient POST https://api.bgm.tv/v0/search/subjects?limit=16&offset=0 -> HTTP 200 bytes=29205 ech_accepted=1
  Bangumi search '葬送的芙莉莲' ok: 5 items
  ```
  即经 BoringSSL ECH 直连 `api.bgm.tv`，服务器接受了 ECH 加密握手（`ech_accepted=1`），搜索返回 5 条结果；不再依赖 HTML 站点，也未触发 TCP timeout。
- MTP 当前未连接，新包尚未推到 Switch；真机复测待部署。

## 说明

- ECH 档能过，依赖其 TLS 指纹与 ECHConfig；如果未来 Cloudflare ECHConfig 轮换，应用已有 `ech.txt` 覆盖与 alidns DoH 刷新逻辑（同一套 `EchClient`）。
- ECH 请求现在被互斥串行化：封面 ECH 与搜索 ECH 可能互等；后续若需要并发可把 BoringSSL 改为线程安全构建，但当前优先保证正确性。
