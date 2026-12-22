# ECH 绕过 bangumi 图床 SNI 阻断 —— 实测与 Switch 侧工程可行性研究

> 日期：2026-12-13
> 环境：Windows + WSL2 (Ubuntu 24.04)，同一物理网络出口（境内网络，GFW 在线）
> 范围：纯研究。未修改 `src/`、`tests/`、`scripts/`，未运行 Eden 测试，未触碰 `build-switch/`。

---

## 0. 结论摘要（TL;DR）

1. **网络层 ECH 绕过：实测失败。** 自建的 ECH curl 工具链本身验证可用（对 defo.ie 的 ECH 握手 `SSL_ECH_STATUS: SUCCESS`，HTTP 200），但对 bangumi 三条图床路由（`lain.bgm.tv`、`wsrv.nl`、`i0.wp.com`）开 ECH 后 **全部仍被 RST**（7/7 次，横跨 4 个 Cloudflare IP、两种 ECH 配置来源）。
2. **失败原因不是工具链，而是 GFW 对 ECH 的专项封锁**：触发条件为「ClientHello 含 ECH 扩展 **且** 外层 SNI = `cloudflare-ech.com` **且** 目标为 Cloudflare IP 段」。鉴别实验证明：同一 IP 上**明文** SNI `cloudflare-ech.com`（不带 ECH 扩展）可以正常握手（301），而带 ECH 扩展即被 RST——与 FOCI 2025 论文《Encrypted Client Hello (ECH) in Censorship Circumvention》记录的 GFW 行为完全一致。Cloudflare 强制所有站点共用 `cloudflare-ech.com` 作外层 SNI 且拒绝其他外层 SNI，因此**Cloudflare 上的 ECH 在当前网络下无解**。
3. 三条图床路由无一可救：`lain.bgm.tv` / `wsrv.nl` 在 Cloudflare 上（只能用被封的 CF ECH）；`i0.wp.com` 根本不发布 ECH 配置（`--ech true` → `ECH: requested but no ECHConfig available`）。
4. **上游 Kazumi 的 ECH 方案（固定 CF IP + `crypto.cloudflare.com` 共享配置）恰好就是被封的组合**，在当前 GFW 下已失效，不应作为默认推荐档依赖。
5. **Switch 侧推荐路线：不做 on-device ECH**，直接走已有的 LAN 代理（`sdmc:/switch/KazumiNX/proxy.txt`，`src/core/curl_http.cpp` 已实现）/ 模拟器侧 PC 本地隧道。交叉编译 wolfSSL 做 ECH 链路在工程上可行，但既然网络层实测不通，做出来也没有收益。

---

## 1. 第一部分：ECH 实测

### 1.1 工具链构建（可复现）

环境限制：无 sudo；WSL 缺 autoconf/automake/libtool/m4；GitHub release 资产与 raw.githubusercontent、boringssl googlesource、dns.google、所有境外 DoH 均不可达。curl.se、ftp.gnu.org、codeload.github.com、api.github.com、doh.pub 可达。

**步骤摘要**（源码与日志均在 WSL `~/ech-build/`，产物在 `~/.local/ech/`）：

1. **构建 autotools 链**（解压即用，无 root，装到 `~/.local/echtools`）：
   ```bash
   # m4 1.4.19 → autoconf 2.72 → automake 1.17 → libtool 2.5.4
   # 每个都是: curl -sL https://ftp.gnu.org/gnu/<pkg>/<pkg>.tar.xz | tar x
   #          ./configure --prefix=$HOME/.local/echtools && make -j24 && make install
   export PATH=$HOME/.local/echtools/bin:$PATH
   ```
2. **wolfSSL 5.8.2**（GitHub 归档无 `configure`，需 autoreconf；官方源码下载域名不可达，用 codeload）：
   ```bash
   curl -sL -o wolfssl.tar.gz https://codeload.github.com/wolfSSL/wolfssl/tar.gz/refs/tags/v5.8.2-stable
   tar xzf wolfssl.tar.gz && cd wolfssl-5.8.2-stable
   autoreconf -fi
   ./configure --prefix=$HOME/.local/ech \
     --enable-tls13 --enable-ech \
     --enable-opensslextra --enable-curl \
     --disable-examples --disable-crypttests --disable-shared --enable-static
   make -j24 && make install
   ```
   - `--enable-ech` 是 wolfSSL 的 ECH 开关（默认关闭，`configure.ac` 明确支持）。
   - **坑 1**：`--enable-keylog` 不被识别，会直接 configure 失败。
   - **坑 2**：curl 8.x 的 `vtls/wolfssl.c` 需要 `OPENSSL_EXTRA`（`wolfSSL_set_min_proto_version`、`wolfSSL_X509_free`、`wolfSSL_CTX_set1_curves_list` 的声明都在该宏或 `HAVE_CURL` 守卫内），必须加 `--enable-opensslextra --enable-curl`，否则编译报 implicit declaration。
3. **curl 8.24.0**（发行 tarball 自带 configure，无需 autoreconf）：
   ```bash
   curl -sL -o curl-8.24.0.tar.xz https://curl.se/download/curl-8.24.0.tar.xz
   tar xf curl-8.24.0.tar.xz && cd curl-8.24.0
   ./configure --prefix=$HOME/.local/ech \
     --with-wolfssl=$HOME/.local/ech --enable-ech \
     --disable-shared --enable-static --disable-dependency-tracking \
     --without-nghttp2 --without-nghttp3 --without-ngtcp2 --without-quiche --without-msh3 \
     --without-brotli --without-zstd --without-libidn2 --without-libpsl \
     --without-librtmp --without-libssh2 --without-libssh --without-libgsasl \
     --without-xattr --without-zlib --disable-ldap --disable-ldaps \
     --with-ca-bundle=/etc/ssl/certs/ca-certificates.crt
   make -j24 && make install
   ```
   - configure 尾部必须出现 `WARNING: ECH is enabled but marked EXPERIMENTAL`（否则 ECH 没开）。

**产物**：

| 路径（WSL 内） | 内容 |
|---|---|
| `~/.local/ech/bin/curl` | ECH 版 curl 8.24.0（静态链接 wolfSSL） |
| `~/.local/ech/lib/libwolfssl.a` | wolfSSL 5.8.2，`HAVE_ECH` + `WOLFSSL_TLS13` + `OPENSSL_EXTRA` |
| `~/.local/echtools/` | m4/autoconf/automake/libtool |
| `~/ech-build/` | 全部源码、configure/make 日志 |
| `~/ech-build/tests/` | 全部测试的 verbose 日志（`*.err`）与产物 |

```
$ ~/.local/ech/bin/curl --version
curl 8.24.0 (x86_64-pc-linux-gnu) libcurl/8.24.0 wolfSSL/5.8.2
Features: alt-svc AsynchDNS ECH HSTS HTTPS-proxy HTTPSRR IPv6 Largefile SSL threadsafe UnixSockets
```

**DoH 端点实测**：curl 的 DoH 是 RFC 8484 POST（`Content-Type: application/dns-message`）。`dns.alidns.com/resolve` **只支持 JSON**（POST wireformat 返回 400）；**`https://doh.pub/dns-query` 支持 wireformat**，是境内唯一可用的 curl DoH 端点。`dns.google`、`cloudflare-dns.com`、`dns.quad9.net`、`dns.adguard-dns.com`、`doh.dns.sb`、`dns.nextdns.io` 全部不可达（000）。ECH 配置也可绕过 DoH：用 alidns JSON API 取 `type=65` 的 `ech="..."` 后以 `--ech ecl:<b64>` 手动传入。

### 1.2 测试矩阵与结果

URL 样例：
`https://lain.bgm.tv/r/400/pic/cover/l/17/c7/554779_oPitO.jpg`

| # | 目标 | 手段 | 目标 IP | 结果 |
|---|------|------|---------|------|
| 1 | lain.bgm.tv | 系统 curl 8.5 明文 SNI（**对照组**） | 172.67.73.67 | ❌ RST (exit 28) |
| 2 | lain.bgm.tv | ECH curl `--ech false`（**对照组**） | 172.67.73.67 | ❌ RST |
| 3 | lain.bgm.tv | `--ech ecl:`（CF 共享配置） | 172.67.73.67 / 172.67.134.140 / 104.21.6.61 / 104.18.6.137×2 | ❌ RST ×5 |
| 4 | lain.bgm.tv | `--ech grease` | 172.67.73.67 | ❌ RST |
| 5 | wsrv.nl | 明文 SNI（**对照组**） | 104.21.91.126 / 104.18.6.137 | ❌ RST ×2 |
| 6 | wsrv.nl | `--ech true --doh-url doh.pub`（自身 RR 内 ech） | 172.67.219.84 / 104.21.91.126 | ❌ RST |
| 7 | wsrv.nl | `--ech ecl:`（自身 RR 配置） | 104.21.91.126 / 104.18.6.137×2 | ❌ RST ×3 |
| 8 | i0.wp.com | `--ech true` | 192.0.77.2 | ❌ 无 ECHConfig → 回退明文 → RST |
| 9 | **defo.ie** | `--ech true --doh-url doh.pub`（**阳性对照**） | 213.108.108.101 | ✅ **HTTP 200 + `SSL_ECH_STATUS: SUCCESS`** |
| 10 | **cloudflare-ech.com** | 明文 SNI、**不带 ECH**（鉴别实验） | 104.18.6.137 | ✅ TLS1.3 握手成功，HTTP 301 |
| 11 | **www.bing.com** | 明文 SNI 到 wsrv 同一 IP（鉴别实验） | 104.21.91.126 | ✅ HTTP 302（IP 未被封） |
| 12 | lain.bgm.tv | 明文 SNI 到**可达** IP（鉴别实验） | 104.18.6.137 | ❌ RST（SNI 被封，与 IP 无关） |
| 13 | crypto.cloudflare.com | `--ech true` | 104.18.6.137 | ⚠️ 服务器 fatal alert (-313) ×3（见 1.4） |

判定：**10 次 bangumi 相关 ECH 尝试（#3/4/6/7/8）全部失败；对照组全部按预期失败；阳性对照 #9 成功。**

### 1.3 关键证据摘录

阳性对照（证明 ECH 工具链与链路可用）：

```
# ~/ech-build/tests/defo.err + defo.html
* HTTPS-RR defo.ie:443: ... ech=<194 bytes>
* ECH: ECHConfig from HTTPS RR
* ECH: imported ECHConfigList of length 194
* SSL connection using TLSv1.3 / TLS13-AES256-GCM-SHA384
< HTTP/1.1 200 OK
SSL_ECH_STATUS: SUCCESS
```

对照组（不开 ECH，plain SNI，被 RST）：

```
# tests/ctrl.err（系统 curl，#1）
*   Trying 172.67.73.67:443...
* Recv failure: Connection reset by peer
* OpenSSL SSL_connect: Connection reset by peer in connection to lain.bgm.tv:443
```

实验组（开 ECH，仍被 RST）：

```
# tests/a.err（#3，lain + ecl @172.67.73.67）
*   Trying 172.67.73.67:443...
* ECH: ECHConfig from command line
* Recv failure: Connection reset by peer
curl: (28) Recv failure: Connection reset by peer

# tests/wsrv_ech.err（#6，wsrv + 自身 RR ech）
* HTTPS-RR wsrv.nl:443: ... ech=<71 bytes>
* ECH: imported ECHConfigList of length 71
* Recv failure: Connection reset by peer

# tests/wp_ech.err（#8，i0.wp.com）
* ECH: requested but no ECHConfig available
```

鉴别实验（定位封锁触发条件）：

```
# tests/cech_plain.err（#10，明文 SNI=cloudflare-ech.com，无 ECH 扩展 → 通）
* SSL connection using TLSv1.3 / TLS13-AES256-GCM-SHA384
< HTTP/1.1 301 Moved Permanently

# tests/bing_ip.err（#11，明文 SNI=bing 到 wsrv 同一 IP → 通）
< HTTP/1.1 302 Found

# tests/lain_10418_1.err（#12，明文 SNI=lain @可达 IP → 封）
* Recv failure: Connection reset by peer
```

### 1.4 机制分析：为什么 ECH 不通

1. **GFW 不是一刀切封 ECH**：defo.ie 的完整 ECH 握手成功穿越（#9）。封锁是**条件触发**的。
2. **触发条件 = ECH 扩展 + 外层 SNI `cloudflare-ech.com` + Cloudflare IP**：
   - 明文 `cloudflare-ech.com`（无 ECH 扩展）→ 通（#10）；
   - 带 ECH 扩展、外层 SNI 为 `cloudflare-ech.com`（Cloudflare 强制值）→ 必封（#3/6/7，10/10 RST，与 IP、配置来源、目标域无关）；
   - 外层 SNI 非 `cloudflare-ech.com` 的 ECH（defo.ie 自有配置）→ 通（#9）。
   - 这与 **FOCI 2025 论文《Encrypted Client Hello (ECH) in Censorship Circumvention》** 记录的 GFW 行为一致：*"To trigger the blocking, the ClientHello message has to contain the ECH extension and the hostname cloudflare-ech.com in the SNI extension — other hostnames do not trigger the ECH-specific blocking... the blocking only occurs in connections to Cloudflare's IP ranges"*（该阻断 2024-11 前后被观测到，同时影响 TLS 与 QUIC）。Cloudflare 文档确认其为所有站点统一使用 `cloudflare-ech.com` 作外层 SNI，且**拒绝外层 SNI 不正确的 ECH 连接**——所以无法通过 `pn:<name>` 改外层 SNI 绕开。
3. **上游 Kazumi 方案 = 被封组合**：`reference/Kazumi/lib/request/core/ech_transport.dart` 固定连 CF IP（`172.67.134.140 / 104.21.6.61 / 172.67.73.67`）+ `crypto.cloudflare.com` 共享 ECH 配置（外层 SNI 即 `cloudflare-ech.com`）。该方案设计时（≤2024）可能有效，但在当前 GFW 规则下正是被精准命中的形态。**上游把 ECH 标为默认推荐档的做法已过时。**
4. **`i0.wp.com` 无 ECH 可用**：其权威 DNS 不发布带 `ech` 的 HTTPS RR（alidns 与 doh.pub 双源确认），Automattic 未部署 ECH。ECH 对这条路由无能为力。
5. **附带发现：DNS 污染严重**。`lain.bgm.tv` 的 A/HTTPS RR 在境内递归上返回互相矛盾的假 IP（`104.244.43.229`=Twitter 段、`45.114.11.25`、`159.65.107.38`、`202.160.130.118`；ipv4hint 出现 `199.59.149.x`=Twitter、ipv6hint 出现 `face:b00c`=Meta），带 ECS（8.8.8.0/24）也一样；HTTPS RR 中 `ech` 属性疑似被剥离。**从境内无法获得该域的干净 DNS**（所有境外 DoH 不可达），故未能直接验证其真实 IP/托管；但参考实现固定 CF IP + 上述封锁形态 + 社区反馈（bgm 讨论区 hosts 换 IP 救图裂）均指向 Cloudflare 托管。
6. **异常项（不影响结论）**：#13 `crypto.cloudflare.com` 自己的 ECH 三次都收到服务器 fatal alert（-313）而非 RST——连接到达了服务器但被拒绝，可能原因：国内 DoH 返回过期/被污染的 ECHConfig（ECHConfig 无签名）、或 curl/wolfSSL 对 CF 行为差异。即使该路径偶尔可达，bangumi 路由的 10/10 RST 是稳定现象。

### 1.5 第一部分结论

> **「网络层 ECH 可绕过 bangumi 图床封锁」——被实测证伪。**
> ECH 客户端链路本身可用（defo.ie 成功），但 bangumi 图床三条路由全部不可救：两条在 Cloudflare 上（GFW 对 CF ECH 专项 RST），一条无 ECH 配置。上游 Kazumi ECH 方案在当前网络下失效。

---

## 2. 第二部分：Switch（libnx/aarch64-none-elf）侧链路评估

### 2.1 switch-curl 的真实 TLS 后端（实查结论）

```
$ dkp-pacman -Qi switch-curl
Name : switch-curl    Version: 7.69.1-5    Depends On: switch-zlib libnx
Build Date: 2024-06-16
```

- **后端既不是 mbedTLS 也不是 OpenSSL/wolfSSL**，而是 devkitPro 自定义的 **`libnx` 后端**：官方 PKGBUILD（devkitPro/pacman-packages `switch/curl/PKGBUILD`）配置为
  `--without-ssl --without-polar-ssl --without-cyassl --without-wolfssl --without-mbedtls --with-libnx --with-default-ssl-backend=libnx`，
  并用 `switch-curl.patch` 新增 `vtls/libnx.c`（实测 `libcurl_la-libnx.o` 20KB，是唯一非空的 vtls 对象，其余 backend 对象均为 824 字节空桩）。
- `libcurl_la-libnx.o` 调用 libnx 的 `sslInitialize / sslCreateContext / sslContextCreateConnection / sslConnectionDoHandshake / sslConnectionRead/Write ...`（`switch/services/ssl.h`）——即 **Switch 系统原生 `ssl:` 服务（SCL）**，TLS 由系统固件完成。`curl-config --feature` 输出 `SSL libz libnx`。
- portlibs 里的 `libmbedtls.a / libmbedx509.a / libmbedcrypto.a` 属于 `switch-mbedtls 2.28.10-1`，**`Required By: switch-ffmpeg`**（供 mpv/ffmpeg 用），与 curl 无关（项目 `CMakeLists.txt:87` 把 mbedtls 链进 `KAZUMI_MPV_LIBS` 也是这个用途）。
- **该后端无 ECH 能力**：系统 `ssl:` 服务 API 没有任何 ECH/HTTPS RR 接口；且 curl 7.69.1 本身早于 ECH 支持（curl 8.8+ 才有 `--ech`）。devkitPro 仓库也无 switch-wolfssl / switch-openssl 包（只有 `switch-curl 7.69.1`、`switch-mbedtls`、3ds/wiiu 系列）。

### 2.2 候选路线评估

| 路线 | 工作量 | 风险 | 结论 |
|---|---|---|---|
| **a. 交叉编译 wolfSSL + 独立 ECH-only 下载器**（WOLFSSL_USER_SETTINGS + 自定义 IO 回调对接 libnx BSD socket，与现有 curl 并存，仅封面走 ECH） | 3–5 天：wolfSSL aarch64-none-elf 交叉 + IO/熵源适配 ~1–2 天，小下载器 ~1 天，联调 ~1 天 | 中：bare-metal 交叉有坑（时钟/随机数/socket 回调），但 wolfSSL 官方支持 user settings + 可移植 IO，**PC 侧已验证 wolfSSL ECH 构建完全可用**，技术风险可控 | **工程可行但当前无收益**：第一部分实测证明 CF ECH 在本网络必被 RST，做出来依然绕不过。仅当出现「非 Cloudflare 的 ECH 前置」（见 d'）时才值得启动 |
| **b. 整体把 switch-curl 换成 wolfSSL 后端** | 5–8 天：重编 curl（移植 devkitPro 的 libnx patch 或改 socket 层）+ wolfSSL 交叉 + CA/验证集成 + 回归 | 高：替换正在工作的系统 SSL 服务路径，封面/接口/代理全链路回归；二进制体积 +1–2MB；丢失系统级证书与 SNI 集成 | **不推荐**。收益（ECH）已被实测否定，风险却全保留 |
| **c. 不做 on-device ECH：真机走 LAN 代理 `proxy.txt`，模拟器侧 PC 本地隧道** | **≈0**：`src/core/curl_http.cpp:26-43` 已实现读取 `sdmc:/switch/KazumiNX/proxy.txt` 并 `CURLOPT_PROXY`；只需部署 | 极低：依赖局域网内一台可出海设备（PC/软路由），是既有能力 | **✅ 推荐**。代理流量对 GFW 只表现为局域网连接，SNI 审查完全失效；与 ECH 实测结论互补——这正是当前唯一被验证有效的路径 |
| **d. ECH 版 OpenSSL fork / rustls 交叉编译** | 5–10 天（比 a 更重：OpenSSL 交叉 + fork 维护状态不确定） | 高：fork 版本漂移、rustls-ffi 交叉更繁琐 | **不推荐**：与 a 同病——网络层不通，投入产出为负 |
| **d'. 自建非 CF ECH 前置**（自有服务器跑支持 ECH 的 Caddy/nginx-ech + 自签域，Switch 侧仍需 a 的 wolfSSL 链路） | 服务器 ~1 天 + a 全部 3–5 天 | 中：需要服务器与域名；外层 SNI 为自有域名（非 `cloudflare-ech.com`），按 #9 的证据**有望通过 GFW** | **远期备选**：这是「不走代理」前提下唯一可能成立的 ECH 形态（defo.ie 已证明非 CF 外层 SNI 的 ECH 可通行）。当前不启动 |

### 2.3 第二部分结论

> **网络层 ECH 绕过已被实测证伪**（对 bangumi 图床路由）；**Switch 侧推荐路线 c**——复用既有 `proxy.txt` LAN 代理 / 模拟器 PC 隧道，不做 on-device ECH。路线 a/d' 仅作为「自建非 CF ECH 前置」远期备选。

---

## 3. 最终建议与下一步

1. **主路线（立即可做）**：真机用 LAN 代理（`proxy.txt` 指向 PC/软路由上的代理端口）；模拟器侧在 PC 上开系统代理/TUN，让模拟器流量继承。这是当前网络下唯一被验证有效的免封锁路径，且**零开发量**。
2. **不要依赖上游 Kazumi 的 ECH 默认档**：其「CF IP + `crypto.cloudflare.com` 共享配置」正是 GFW ECH 专项封锁的目标形态（10/10 RST）。如需在 UI 上呈现网络选项，应把 ECH 降级为「实验/可能失效」，把代理作为推荐档。
3. **若未来必须免代理**：走路线 d'（自建非 CF ECH 前置），先在 PC 侧用本报告的 ECH curl 验证「自有域 ECH 可通行」（预期可行，依据 #9），验证通过再评估是否值得为 Switch 交叉编译 wolfSSL（路线 a）。
4. **可复现材料**：全部构建/测试脚本已归档于 `docs/ech-research-scripts/`（`build_autotools.sh`、`build_wolfssl.sh`/`rebuild_ech.sh`、`ech_test1~5.sh` 等）；WSL 内产物 `~/.local/ech/`，全部测试日志 `~/ech-build/tests/*.err`。

## 附录 A：核心测试命令速查

```bash
ECHCURL=$HOME/.local/ech/bin/curl
ECL=$(curl -s -H 'accept: application/dns-json' \
  'https://dns.alidns.com/resolve?name=crypto.cloudflare.com&type=HTTPS' \
  | python3 -c "import json,sys,re;d=json.load(sys.stdin);s=[a['data'] for a in d['Answer'] if a['type']==65][0];print(re.search(r'ech=\"([^\"]+)\"',s).group(1))")

# 阳性对照（应成功）
$ECHCURL --ech true --doh-url https://doh.pub/dns-query -v \
  https://defo.ie/ech-check.php | grep SSL_ECH_STATUS

# 对照组（应失败：plain SNI 被 RST）
$ECHCURL --ech false --resolve lain.bgm.tv:443:172.67.73.67 -v -o /dev/null -m 25 \
  https://lain.bgm.tv/r/400/pic/cover/l/17/c7/554779_oPitO.jpg

# 实验组（实测失败：ECH 仍被 RST）
$ECHCURL --ech "ecl:$ECL" --resolve lain.bgm.tv:443:172.67.73.67 -v -o /tmp/cover.jpg -m 25 \
  https://lain.bgm.tv/r/400/pic/cover/l/17/c7/554779_oPitO.jpg
```

## 附录 B：引用与依据

- curl `docs/ECH.md`（curl 8.24.0 源码内）：ECH 支持 AWS-LC/BoringSSL/OpenSSL/Rustls/wolfSSL；`--ech true|false|grease|hard|ecl:<b64>|pn:<name>`。
- wolfSSL `configure.ac`（5.8.2）：`--enable-ech`（默认 disabled，加 `-DHAVE_ECH`）。
- devkitPro/pacman-packages `switch/curl/PKGBUILD` + `switch-curl.patch`：switch-curl 的 libnx TLS 后端来源。
- libnx `include/switch/services/ssl.h`：系统 `ssl:` 服务 API（无 ECH）。
- FOCI 2025, *Encrypted Client Hello (ECH) in Censorship Circumvention*, petsymposium.org/foci/2025/foci-2025-0016.pdf：GFW「ECH 扩展 + 外层 SNI cloudflare-ech.com + CF IP」专项阻断的观测记录。
- Cloudflare ECH 文档：全站共用 `cloudflare-ech.com` 外层 SNI、拒绝不正确的外层 SNI。

---

## 补充实验（23:0x-23:20，运行上游 Kazumi Windows 版 2.5.0 对比）——重要修正

> 本节由后续 A/B 实验补充，修正"第 0 节结论 2"的部分表述。

### 现象

在同一台机器、同一网络、几乎同一时刻（23:16-23:17）：

| 客户端 | TLS 栈 | ECH | 结果 |
|---|---|---|---|
| 上游 Kazumi 2.5.0（Windows，MSIX） | Flutter/**BoringSSL** | 开（默认档，钉死 IP 172.67.134.140 + crypto.cloudflare.com 配置 + alidns DoH 223.5.5.5） | ✅ **海报全部加载**。清空图片缓存（%TEMP%/libCachedImageData，18 文件 8.3MB）后重启，再次全部成功；TCP 到 172.67.134.140:443 建立 7 条长连接（23:07 首次、23:16 重启后重建） |
| 自建 ECH curl 8.24 | **wolfSSL** 5.8.2 | 开（--ech true，同钉死 IP + 同 DoH） | ❌ RST |
| 自建 ECH curl 8.24 | wolfSSL | 关（明文 SNI） | ❌ RST |

上游 Kazumi 的 ECH 配置经 DoH 解码确认 public_name = `cloudflare-ech.com`（与第 1 节被封组合一致），即**封锁触发条件相同、外层 SNI 相同、目标 IP 相同，唯一显著差异是客户端 TLS 栈指纹（BoringSSL vs wolfSSL 的 ClientHello 形状）**。

### 修正后的结论

1. **GFW 对 ECH 的封锁是客户端指纹敏感的，不是绝对的**：BoringSSL 类 ClientHello 当前可通过，wolfSSL 类 ClientHello 被 RST。与第 1 节"10/10 RST"并不矛盾——那只证明 wolfSSL 指纹被封，不能外推到所有栈。
2. 上游 Kazumi 的 ECH 方案（钉死 CF IP + crypto.cloudflare.com 配置 + alidns DoH）**在当前网络仍然有效**（此前"上游方案已失效"的判断不成立）。
3. `lain.bgm.tv` 的 DNS 应答确认被污染：经 alidns DoH 查询其 HTTPS RR 返回假记录（A=108.160.172.208 / AAAA=2a03:2880:f102:…face:b00c，Facebook 段）。自建 ECH 链路必须钉死 Cloudflare IP，不能信任任何对 bgm 域的递归解析（含 DoH）。
4. `crypto.cloudflare.com` 的 ECH 配置 public_name 同样是 `cloudflare-ech.com`（全 CF 共享），不存在"换外层 SNI 绕过"的捷径。

### 对 KazumiNX 的可行路径（更新）

| 平台 | TLS 栈来源 | ECH 可行性 |
|---|---|---|
| 模拟器 Eden | 宿主进程的 TLS（yuzu 系 ssl: HLE，OpenSSL 类） | 应用侧无法注入 ECH；模拟器出海报仍走 `proxy.txt` → PC 代理 |
| 真机 Switch（现有栈） | 系统 `ssl:` 服务 | 无 ECH 能力 |
| 真机 Switch（自建栈） | 交叉编译 **BoringSSL**（aarch64-none-elf + libnx socket + DoH + 钉死 IP） | **网络路径已被证明活着**，工程量大于 wolfSSL（gn/ninja 构建、需 Go 工具链、库体积约 2-4MB）；wolfSSL 路线因指纹被封已排除 |

### 遗留验证（未做）

- 未抓包对比 wolfSSL 与 BoringSSL 的 ClientHello 差异（扩展顺序/GREASE/填充），"指纹敏感"仍是从行为反推的结论。
- 未验证 ECH 封锁是否随时间波动（今晚 21:00-23:20 窗口内 wolfSSL 始终被 RST，可视为稳定）。

### 证据文件

- Kazumi 截图：`C:\Users\MSI\AppData\Local\Temp\opencode\kazumi-shots7\pw-002.png`（海报网格）及 kazumi-shots4/shots6
- Kazumi 数据：`%LOCALAPPDATA%\Packages\com.flutter.kazumi_wbnnev551gwxy\LocalCache\Roaming\com.example\kazumi\hive\setting.hive`（无 imageAcceleration 键 = 默认 ech）
