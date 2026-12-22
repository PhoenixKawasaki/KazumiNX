# BoringSSL ECH 指纹验证（PC x64 判定实验）+ Switch (aarch64-none-elf/libnx) 交叉编译评估

> 日期：2026-12-13（深夜窗口，与 `ech-switch-research.md` 补充实验同一物理网络出口）
> 环境：Windows + WSL2 (Ubuntu 24.04)；devkitPro 在 `/opt/devkitpro`（devkitA64 GCC 16.1.0 + libnx）
> 范围：纯研究。未修改 `src/`、`tests/`、`scripts/`，未运行 Eden，未触碰 `build-switch/`、`build-host/`。
> 前置阅读：`docs/ech-switch-research.md`（尤其"补充实验"一节：上游 Kazumi/Flutter-BoringSSL 能加载海报、自建 wolfSSL ECH 10/10 被 RST）。

---

## 0. 结论摘要（TL;DR）

1. **第一部分（判定实验）：通过。** 自建 **curl 8.24 + BoringSSL(main)** 工具链，以上游 Kazumi 的完全相同参数（钉死 `172.67.134.140` / `104.21.6.61` + `crypto.cloudflare.com` 的 ECH 配置 + alidns DoH 取配置）请求 `lain.bgm.tv` 封面：
   - **ECH 开：8/8 全部成功**（4 次封面 200+JPEG 魔数、2 次 `/cdn-cgi/trace` 200 且 **`sni=encrypted`**（Cloudflare 服务器侧确认 ECH 生效）、1 次 crypto.cloudflare.com 301、1 次 wsrv.nl TLS 成功）；
   - **ECH 关（同栈同 IP 明文）：4/4 全部 RST**。
   - 同一时刻、同一栈、同一 IP，唯一变量是「是否带 ECH 的 BoringSSL ClientHello」→ **指纹假设被直接证实**：GFW 的 ECH 封锁对 BoringSSL 类 ClientHello 不生效。这就是 Switch ECH 路线的立项依据。
2. **第二部分（Switch 交叉编译）：原型一次编成，无需修改 BoringSSL 源码。** devkitA64 (aarch64-none-elf GCC 16.1) + 自定义 CMake 工具链 + `OPENSSL_NO_ASM=1`，`libcrypto.a`(39.9MB) + `libssl.a`(37.0MB) 一次构建成功（成员为真实 AArch64 ELF64）。
3. 真正的工程量不在编译，而在**两个链接层适配点**（均已定位到符号级）：
   - **熵源**：Switch 构建落到 BoringSSL 的 `getentropy()` 路线，而 devkitA64 newlib 的 `getentropy()` 转调 `_getentropy_r`（无实现）→ 需 ~8 行 shim 接 libnx `splGetRandomBytes`；
   - **pthread**：BoringSSL 引用 11 个 pthread 符号，devkitA64 **没有任何 pthread 实现**（`libpthread.a` 是 820 字节 dummy；libc/libnx 均无）但有 **C11 threads 实现**（`mtx_*`/`thrd_*`/`call_once` 在 libc.a）→ 写 ~150 行 pthread shim，或（仅单线程使用场景）用官方宏 `OPENSSL_NO_THREADS_CORRUPT_MEMORY_AND_LEAK_SECRETS_IF_THREADED` 直接关闭。
4. **工作量估计：Switch 侧 ECH-only 下载器共 3.5–6 人日**（shim 打通 1.5–2；ECH 握手+DoH+下载验证 1–2；接入 KazumiNX 1–2）。体积代价：最终链接增量估 **1.5–2.5MB**（wolfSSL 约 0.5–0.8MB）。
5. **建议**：LAN 代理仍是主路线（零成本）；BoringSSL ECH 作为「无代理网络环境的增强档」立项，按阶段推进（见 §4），阶段 1 用 1–2 人日即可在真机上收敛全部技术风险。

---

## 1. 第一部分：PC x64 BoringSSL ECH 能否通过 GFW（判定实验）

### 1.1 工具链构建（全部可复现，脚本见 `docs/boringssl-scripts/`）

产物：WSL `~/.local/go`、`~/.local/boringssl`、`~/.local/echb/bin/curl`；源码与日志在 `~/bs-build/`。

| 步骤 | 要点 | 脚本 |
|---|---|---|
| Go 1.23.4 | `golang.google.cn/dl/go1.23.4.linux-amd64.tar.gz` 解压到 `~/.local/go`（境内镜像，无需 sudo） | `bs_fetch.sh` |
| BoringSSL main | `codeload.github.com/google/boringssl/tar.gz/refs/heads/main`（**坑：webmproject/boringssl 已 404**，GitHub 镜像迁至 google/） | `bs_fetch.sh` |
| BoringSSL x64 | `cmake -G "Unix Makefiles"`（无 ninja 也可，官方推荐 ninja 非必需）+ `make -j24 --target crypto ssl`；**CMake install 目标在本配置下不可用**，手动布置 `lib/libcrypto.a libssl.a + include/openssl` 供 curl 使用 | `bs_build_boringssl.sh` |
| curl 8.24.0 | `./configure --with-openssl=$HOME/.local/boringssl --enable-ech`（BoringSSL 走 OpenSSL 兼容层，curl 对其 ECH 支持在 `OPENSSL_IS_BORINGSSL` 分支） | `bs_build_curl_boring.sh` |

两个必须记录的坑：

1. **`configure: error: OpenSSL libs and/or directories were not found!`**：新版 BoringSSL 的 `libssl.a` 内部是 **C++**（`std::variant`、异常处理等，链接测试报 `__cxa_begin_catch / __gxx_personality_v0 / operator delete(void*, unsigned long)` 未定义）。解法：`export LIBS="-lstdc++"` 再 configure。这也是 Switch 侧的体积/运行时提示（libssl 需要 libstdc++ 或按需裁剪异常）。
2. configure 成功标志：`SSL: enabled (BoringSSL)` + `ECH: enabled (--disable-ech)` + `WARNING: ECH is enabled but marked EXPERIMENTAL`；产物 `Features` 含 `ECH HTTPSRR`：

```
curl 8.24.0 (x86_64-pc-linux-gnu) libcurl/8.24.0 BoringSSL
Features: alt-svc AsynchDNS ECH HSTS HTTPS-proxy HTTPSRR IPv6 Largefile SSL threadsafe UnixSockets
```

### 1.2 实验矩阵与结果

目标 URL：`https://lain.bgm.tv/r/400/pic/cover/l/17/c7/554779_oPitO.jpg`
ECH 配置：alidns JSON DoH `crypto.cloudflare.com` type=65 的 `ech=` 字段（96 字符 b64），`--ech ecl:<b64>` 传入（与上游 Kazumi 完全一致）。

| # | 客户端栈 | 手段 | 钉死 IP | 结果 |
|---|---|---|---|---|
| 0 | BoringSSL curl | defo.ie `--ech ecl:`（ECL 经 doh.pub wireformat 手工解析） | — | ✅ **`SSL_ECH_STATUS: SUCCESS`**（工具链 ECH 功能阳性对照） |
| 1 | BoringSSL curl | `--ech false`（明文 SNI，对照） | 172.67.134.140 | ❌ RST (exit 35) |
| 2 | BoringSSL curl | `--ech ecl:` ×3 | 172.67.134.140 | ✅ **3/3 HTTP 200 + `ffd8ff` JPEG 魔数（58341 字节）** |
| 3 | BoringSSL curl | `--ech ecl:` | 104.21.6.61 | ✅ 200 + JPEG |
| 4 | BoringSSL curl | `--ech true`（自动 HTTPS RR；lain.bgm.tv DNS 污染 → 拿不到真配置 → 回退明文） | 172.67.134.140 | ❌ RST（符合预期，作对照） |
| 5 | 系统 curl 8.5 | 明文 SNI（基线对照） | 系统 DNS | ❌ RST (exit 28) |
| 6 | BoringSSL curl | `lain.bgm.tv/cdn-cgi/trace` + `--ech ecl:` | 172.67.134.140 | ✅ **HTTP 200，`sni=encrypted`**（服务器侧确认 ECH 接受）+ `tls=TLSv1.3` |
| 7 | BoringSSL curl | 同上 | 104.21.6.61 | ✅ **`sni=encrypted`** |
| 8 | BoringSSL curl | trace 明文对照 `--ech false` | 172.67.134.140 | ❌ RST (exit 35) |
| 9 | BoringSSL curl | `crypto.cloudflare.com` + `--ech ecl:` | 172.67.134.140 | ✅ 301（CF ECH 对同栈同 IP 可用） |
| 10 | BoringSSL curl | `wsrv.nl` + `--ech ecl:` | 172.67.134.140 | ✅ TLS/ECH 成功（应用层 404 为测试 URL 参数问题，连接与握手完好） |

**统计：ECH 开 = 8/8 成功；ECH 关（同栈同 IP）= 4/4 RST；另有 wolfSSL 的历史 RST 10/10 作为跨栈对照。**

### 1.3 关键证据

服务器侧 `sni=encrypted`（#6/7，Cloudflare trace 自己报告 ECH 生效，这是比 verbose 更强的证据——客户端无法伪造此输出）：

```
# ~/bs-build/tests/trace_ech.txt (@172.67.134.140)
h=lain.bgm.tv
http=http/1.1
loc=CN
tls=TLSv1.3
sni=encrypted          ← ECH 被服务器接受，内层 SNI lain.bgm.tv 已加密
```

同一命令去掉 ECH 立即 RST（#8：`exit=35, code=000`），明文封面/trace 在两个 IP 上 0/5 成功。

阳性对照（BoringSSL 栈对非 CF 域的 ECH 同样工作，排除「只是碰巧过了某条宽松规则」）：

```
# ~/bs-build/tests/defo.html
SSL_ECH_STATUS: SUCCESS <img src="greentick-small.png" ...>
* ECH: ECHConfig from command line
* SSL connection using TLSv1.3 / TLS_AES_128_GCM_SHA256
```

判定逻辑闭环：**同栈、同 IP、同一时刻，唯一变量是 ClientHello 里是否有 ECH 扩展** → 明文必 RST，ECH 必通 → 通过与否由 TLS 客户端指纹决定，与目标 IP/配置来源无关。此前 wolfSSL 的 10/10 RST 是同一规则的另一面。

### 1.4 结论与严谨性边界

> **「换成 BoringSSL 类客户端后 ECH 能过 GFW」——实测证实。** 上游 Kazumi 的 ECH 方案（钉死 CF IP + crypto.cloudflare.com 配置 + alidns DoH）在当前网络有效，且该有效性可迁移到自建客户端（curl+BoringSSL 同参数 7/7 通过）。

边界与遗留：

1. curl+BoringSSL 的 ClientHello ≠ Flutter 的（GREASE、key_share 组合、ALPN 只有 http/1.1 vs h2、padding 等）。本次证明 GFW 的判定**宽松到覆盖 curl-BoringSSL 形态**；Switch 实现直接用 BoringSSL 默认行为即可（无需复刻 Flutter 细节）。ClientHello 抓包对比仍未做（可用 `tcpdump -w` + wireshark 离线分析，列入后续验证）。
2. `--ech true` + `--doh-url doh.pub` 的自动取配置路径两次失败（一次拿不到 ECHConfig、一次 DoH 域名解析失败 exit 6）——**生产实现不要依赖运行时 DoH 自动模式**，用 JSON/wireformat 手工解析 + `ecl:` 注入（本报告 `ech_rr.py` 已给出 wireformat 解析实现，defo.ie 验证可用）。
3. GFW 规则随时间漂移（wolfSSL 指纹今晚仍稳定被封）——上线后的 ECH 模块必须保留开关与降级路径。
4. `--ech hard` 无法与 `ecl:` 组合（curl 的 `--ech` 值是单关键字），「ECH 强制不可回退」的严格模式在 curl 8.24 里不可表达；服务器侧 `sni=encrypted` 证据已足够，无需补测。

---

## 2. 第二部分：aarch64-none-elf (libnx) 交叉编译评估

### 2.1 结果：原型一次编成，零 BoringSSL 源码补丁

环境：devkitA64 (GCC 16.1.0)、libnx（`/opt/devkitpro/libnx`）、host Go 1.23.4（仅用于 err_data.c 生成）、cmake 3.28 + Unix Makefiles（无 ninja）。

工具链文件 `bs_switch_toolchain.cmake`（要点）：

```cmake
set(CMAKE_SYSTEM_NAME Generic)          # 不用 devkitPro 官方 Switch.cmake（其面向 .nro 应用工程，要求 switch-pkg-config）
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)   # 跳过可执行链接自检
# aarch64-none-elf-gcc/g++/gcc-ar/gcc-ranlib + -D__SWITCH__ -march=armv8-a -mtune=cortex-a57 -mtp=soft
# + -I$LIBNX/include -I$PORTLIBS/switch/include
```

构建：`cmake -DOPENSSL_NO_ASM=1` → `make --target crypto ssl`：

| 产物 | 原始 .a | strip --strip-debug 后 | 说明 |
|---|---|---|---|
| `build-nx/libcrypto.a` | 39.87 MB | **3.58 MB** | 成员为 AArch64 ELF64 REL（readelf 验证） |
| `build-nx/libssl.a` | 37.00 MB | **1.16 MB** | 含 C++ 代码（tls13_client.cc 用 std::variant） |

- 静态库归档体积 ≠ 链接增量：最终 NRO 只拉取被引用的 `.o`，**预计真实链接增量 1.5–2.5MB**（对照 wolfSSL 全量 ~0.5–0.8MB）。
- **BoringSSL 源码零补丁**。唯一构建层问题：main 分支 `go.mod` 要求 go ≥ 1.27.4 → GOTOOLCHAIN 自动下载需 `GOPROXY=https://goproxy.cn,direct`（proxy.golang.org 不可达）。
- `OPENSSL_NO_ASM` 是性能预留项：先跑通，后续可试 `-march=armv8-a+crc+crypto` 开 aarch64 asm（AES-GCM/SHA 提速）。

### 2.2 必须适配点清单（符号级，均已实测确认）

**(A) 熵源 —— 必改，~8 行。**
Switch 构建（`__SWITCH__` 不属于 BoringSSL 的任何平台分支）落到 `crypto/rand/getentropy.cc` 路线（`internal.h`：`OPENSSL_LINUX→urandom`、`OPENSSL_WINDOWS→windows`、其余→`OPENSSL_RAND_GETENTROPY`）。devkitA64 newlib 的 `getentropy()`（libc.a `sysgetentropy.o`，已验证反汇编）只是转调 **`_getentropy_r`，后者无任何实现**。Shim：

```c
Result r = splGetRandomBytes(buf, len);   // libnx: services/spl.h:96
// 失败回退 csrngGetRandomBytes / envGetRandomSeed
```

**(B) pthread —— 二选一。**
BoringSSL（默认 `OPENSSL_THREADS` → `OPENSSL_PTHREADS`，`crypto/thread_pthread.cc`）引用的未解析符号：

```
pthread_once, pthread_mutex_lock/unlock,
pthread_rwlock_rdlock/wrlock/unlock/destroy,
pthread_key_create, pthread_getspecific, pthread_setspecific
```

devkitA64 的 pthread 现状（实测）：`include/pthread.h` 声明存在，但 `libpthread.a` 是 820 字节 dummy、libc.a / libnx.a **均无实现**；而 **C11 threads 在 libc.a 有真实现**（`mtx_*`/`thrd_*`/`cnd_*`/`call_once`）。
- 方案 A（推荐，正式版）：~150 行 shim——`pthread_once→call_once`、`pthread_mutex_*→mtx_*`、`pthread_key_*/getspecific/setspecific→tss_*`、rwlock 用 mtx+cnd 惯用法实现；
- 方案 B（原型验证用）：编译加 `-DOPENSSL_NO_THREADS_CORRUPT_MEMORY_AND_LEAK_SECRETS_IF_THREADED`（BoringSSL 官方提供的单线程模式，`include/openssl/target.h` 明确警告仅限单线程场景）——若 ECH 下载器只在单一线程使用 BoringSSL，可接受。

**(C) 其余未解析符号 —— newlib 基本齐，个别 stub。**
`malloc/mem*/str*/snprintf/time` 等由 newlib 提供；`fcntl/read/write/close`（err 输出路径）走 devkitPro newlib 的 retarget，若链接缺再补 stub；`freeaddrinfo` 由 libnx socket 垫片提供。BoringSSL **自身无 socket 代码**（全 BIO 回调），不存在 `OPENSSL_NO_SOCK` 类问题。

**(D) 应用层组装（非库适配，是工作量主体）。**
curl 不上 Switch（devkitPro switch-curl 是 7.69 + libnx ssl: 后端，无 ECH）。需自写 ~300–500 行 ECH-only 下载器：
1. BIO 回调接 libnx BSD socket（`socket/connect/send/recv`，已确认 libnx 提供 `<sys/socket.h>`/`netdb.h`）；
2. DoH JSON 取 `crypto.cloudflare.com` ECL（alidns `resolve?name=...&type=HTTPS`，HTTP GET 即可，无需 ECH）；
3. `SSL_CTX_set1_ech_config_list` + 钉死 IP（`lain.bgm.tv` DNS 污染，绝不能走递归解析）+ SNI=lain.bgm.tv；
4. CA 验证：自带 CA bundle 到 SD 卡（或只 pin CF 域名链）；
5. JPEG 魔数校验 + 失败回退（明文/代理/缓存）。

### 2.3 先例与生态现状（实查）

| 检查项 | 结果 |
|---|---|
| GitHub `boringssl+libnx` / `nintendo-switch+boringssl` / `boringssl+switch` 仓库搜索 | **0 个可用前例**（无现成 switch-boringssl port；仅命中无关的 Android LSPosed 模块） |
| devkitPro 官方 `cmake/Switch.cmake` | 存在但面向 `.nro` 应用工程（`CMAKE_SYSTEM_NAME=NintendoSwitch` + 强制 `switch-pkg-config`）；做纯静态库用本文的 Generic 工具链更简 |
| devkitPro `switch-curl 7.69.1` | libnx `ssl:` 系统服务后端（见前报告 §2.1），无 ECH，与本路线无关 |
| wiliwili (`xfangfang/wiliwili`) | 无法确认其 TLS 栈（3rdparty 目录 API 404、raw.githubusercontent 断网）；按其 switch 构建用 switch-curl 推断为 libnx ssl: 后端，不构成 boringssl 前例 |

结论：**无前例可抄，但适配面极小且已全部定位**（A ~8 行、B ~150 行或 0 行、C 0–2 个 stub）。

### 2.4 与 wolfSSL 路线对比（路线选择依据）

| 维度 | BoringSSL（本路线） | wolfSSL（前报告路线 a） |
|---|---|---|
| GFW 实测 | ✅ 8/8 通过（本次） | ❌ 10/10 RST（指纹被封） |
| 构建 | cmake+make，Switch 原型**零补丁**；需 Go（构建期） | autotools + user_settings，需 autoreconf 链 |
| 依赖适配 | getentropy shim + pthread shim（或单线程宏） | IO 回调 + 熵源适配（wolfSSL 官方支持 user IO） |
| 体积 | ~1.5–2.5MB 链接增量（ssl 为 C++） | ~0.5–0.8MB |
| ECH API | `SSL_CTX_set1_ech_config_list`（原生） | `wolfSSL_CTX_set1_ECHConfigs`（`--enable-ech`） |
| 维护性 | Google 主线，ECH 是 CF/Chrome 主推方向 | ECH 为可选项，版本漂移风险小 |

**wolfSSL 路线因指纹被 GFW 封杀而排除**（无论工程上多轻量），BoringSSL 是唯一实测可用的自建栈。

---

## 3. 最终建议：Switch ECH 链路做不做、怎么拆阶段

**做——作为「无代理网络环境的增强档」立项**；LAN 代理（`proxy.txt` → PC/软路由）仍是默认主路线，两者互补：代理覆盖「有局域网出海设备」场景，ECH 覆盖「裸网直连」场景（含便携热点）。

分阶段：

| 阶段 | 内容 | 产出/退出条件 | 估计 |
|---|---|---|---|
| **0（已完成，本次）** | PC 判定实验 + Switch 交叉原型 | 指纹假设证实；libcrypto.a/libssl.a 编出；适配点定位 | 0 |
| **1：真机握手验证** | 两个 shim（熵源 + pthread 或单线程宏）+ 最小 TLS client（BIO 接 libnx socket）连 `crypto.cloudflare.com`，然后 lain.bgm.tv ECH 握手 | 真机日志出现 `sni=encrypted`（或封面 200+JPEG）；**风险全部收敛于此** | 1.5–2 人日 |
| **2：ECH-only 下载器** | DoH 取 ECL + 钉死 IP 列表 + 下载封面 + JPEG 校验 + 超时/回退逻辑 | 独立可测模块（不动现有 curl 链路） | 1–2 人日 |
| **3：接入 KazumiNX** | CMakeLists 集成、封面路由按配置切换（代理/ECH/明文）、失败自动降级、缓存兼容 | 可发布档位 | 1–2 人日 |

风险与对策：
1. **GFW 策略漂移**（最大风险）：ECH/明文/代理三档共存 + 运行时可配；ECH 失败自动回退代理或缓存。
2. **体积**：~2MB 代码增量对 NRO 可接受；如需瘦身可裁 decrepit/tool/不需要的算法（BoringSSL 支持 `OPENSSL_SMALL`）。
3. **CPU 性能**：`OPENSSL_NO_ASM` 下握手/加解密为纯 C；封面下载场景吞吐无压力，如需优化再开 aarch64 asm。
4. **单线程宏的正确性**：若用方案 B，必须保证 BoringSSL 仅单线程访问（KazumiNX 封面下载器场景成立；多线程化前必须换方案 A）。

可复现材料：
- 脚本：`docs/boringssl-scripts/`（`bs_fetch.sh` → `bs_build_boringssl.sh` → `bs_build_curl_boring.sh` → `bs_test_ech1/2/3.sh`、`ech_rr.py`；`bs_probe_libnx.sh`、`bs_switch_toolchain.cmake`、`bs_cross_build.sh`、`bs_verify_artifacts.sh`）
- WSL 产物：`~/.local/echb/bin/curl`（BoringSSL ECH curl）、`~/.local/boringssl`、`~/bs-build/boringssl-main/build-nx/*.a`（Switch 静态库原型）、全部测试日志 `~/bs-build/tests/`

---

## 阶段 1 实施报告（2026-12-14，Eden 模拟器实测）—— ECH 在 Switch 端打通 ✅

> 本节为 §3 阶段 1 的执行结果。范围：新增 `tests/ech_probe/`（独立 NRO 探针）、`scripts/build_ech_probe.sh`、`scripts/test_ech_probe.ps1`、`docs/boringssl-scripts/{bs_cross_build_st.sh, ch_dump_server.py, bs_ch_reference.sh}`；未改动主应用 `src/`。

### 1. 结果：验收达成（8/9 PASS，ech-grease 为预期内诊断项）

探针完整日志（`build-logs/ech-probe/20261214-124220/ech-probe.log`）关键行：

```
[PASS] raw-http:        recv 157B: HTTP/1.0 404 Not Found          ← bsd 裸 TCP 收发可用
[PASS] sanity-alidns:   HTTP/1.1 200 OK resp=730B                  ← 自管 TLS(去 GFW 因素)完整可用
[PASS] ech-trace-lain:  HTTP/1.1 200 OK [sni=encrypted]            ← 服务器侧确认 ECH 生效 ★
[PASS] ech-cover-lain:  resp=59326B body=58354B                    ← ECH 下载封面成功（chunked，JPEG 魔数在 resp 内）★
[PASS] plain-control:   预期失败 errno=104 (ECONNRESET)            ← 同栈同 IP 去掉 ECH 即被 GFW RST ★
[PASS] ech-trace-wsrv:  HTTP/1.1 200 OK [sni=encrypted]            ← 第二条 CF 图床路由同样通过
[FAIL] ech-grease:      blocked errno=104                          ← 预期：GREASE 的外层 SNI 仍是明文 lain.bgm.tv，撞明文封锁
TLSv1.3 + TLS_CHACHA20_POLY1305_SHA256，ech_accepted=1
```

**结论：Switch 侧 BoringSSL（单线程宏、-fPIC、OPENSSL_NO_ASM）的 ECH ClientHello 能通过 GFW 并被 Cloudflare 服务器侧确认（`sni=encrypted`）。** 同栈同 IP 的明文对照被 RST，差异变量就是 ECH —— 阶段 1 的全部技术风险收敛。

### 2. ClientHello 指纹对比（§1.4 "遗留验证"项关闭）

用 `docs/boringssl-scripts/ch_dump_server.py`（PC 4430 端口）分别抓取 Switch 探针与 PC curl-BoringSSL 的 ClientHello（`bs_ch_reference.sh`）：

| 维度 | Switch 探针 | PC curl 8.24+BoringSSL main |
|---|---|---|
| 记录大小 | 1654B | 1654B |
| cipher 列表 | 17 个，hex 逐字节相同 | 相同 |
| EXT_ORDER | server_name→ECH→extended_master_secret→renegotiation→groups→ec_point→session_ticket→ALPN→sig_algs→key_share→psk_modes→supported_versions | 相同 |
| supported_groups | **0x11ec(X25519MLKEM768)**, x25519, secp256r1, secp384r1 | 相同 |
| key_share | 0x11ec(1216B) + x25519(32B) | 相同 |
| 外层 SNI | cloudflare-ech.com | 相同 |

仅 client_random / key_share 内容 / ECH 密文不同（每次连接本就随机）。**Switch 构建的 ClientHello 与已验证过 GFW 的 PC 形态在指纹上等价**；注意 1654B 中含 MLKEM 后量子密钥份额，GFW 对该形态放行。

### 3. 新发现的适配点（§2 评估未覆盖，均已实测定位）

1. **`-fPIC` 必需**：NRO 位置无关加载（devkitA64 pic multilib），非 PIC 静态库最终链接报 `read-only segment has dynamic relocations`。已在 `bs_switch_toolchain.cmake` 与 `bs_cross_build_st.sh` 中加入。
2. **`-DCMAKE_C_FLAGS` 会整体覆盖工具链的 `CMAKE_C_FLAGS_INIT`**：追加宏时必须带全量基础 flags（`-D__SWITCH__ -march=armv8-a -mtune=cortex-a57 -mtp=soft -I libnx -I portlibs`），否则丢失 `__SWITCH__` 和 libnx 头文件路径（曾致 `sys/socket.h: No such file`）。
3. **单线程宏库**：`build-nx-st`（新目录，保留 `build-nx` 作阶段 0 证据）。`OPENSSL_NO_THREADS_CORRUPT_MEMORY_AND_LEAK_SECRETS_IF_THREADED` 构建 + 探针同宏编译，`nm -u` 验证 pthread 依赖清零。ImageLoader 为单工作线程模型，该配置可直接沿用到阶段 3。
4. **熵源 shim**：`tests/ech_probe/shims.c` 提供 `_getentropy_r`（**不能**覆盖 `getentropy`——newlib arc4random/chacha 也引用它，会拉入 sysgetentropy.o 重复定义）。链路 `splGetRandomBytes → csrngGetRandomBytes → envGetRandomSeed`，Eden 实测 spl 可用（rng_path=1，两次调用熵不同）。
5. **Eden bsd HLE：`setsockopt(SO_*TIMEO)` 会破坏 recv 路径**（optval 为 Switch 16B timeval，Eden 断言要求 4B，随后所有 recv 瞬间返回 errno=116 ETIMEDOUT）。**Eden 上必须跳过 SO_RCVTIMEO/SO_SNDTIMEO**（探针用开关文件 `sdmc:/switch/KazumiNX/ech-probe-notimeout.txt` 控制）。真机未验证；**阶段 3 建议用 select() 实现超时**（与主应用 curl 路径一致，两平台通用）。
6. **Eden console stdout 全缓冲**：`logf` 必须逐行 `fflush(stdout)`，否则整块（~1KB）冲刷会在第 3 次冲刷处无限卡死（两次复现，冻在 summary 与 PROBE DONE 之间）。
7. **`appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend)`**：与 borealis 一致；Eden CLI 无焦点概念，默认模式会冻结 applet。
8. 其余按计划落位：自定义 BIO（BIO_meth_new + send/recv，弃用 BIO_s_socket 因其走 read/write 在 devkitPro 上支持度未知）、钉死 CF IP、内置 ECL + `sdmc:/switch/KazumiNX/ech.txt` 热更、BIO EOF/RST 区分（errno=104=ECONNRESET 为 GFW RST 特征）。

### 4. 探针工件与复跑

```
tests/ech_probe/{main.cpp, shims.c, CMakeLists.txt}   # 2.3MB NRO（符合 §2.2 的 1.5–2.5MB 预估）
scripts/build_ech_probe.sh                             # WSL 构建
scripts/test_ech_probe.ps1                             # Eden 自动化（断言 raw-http/sanity/ech-trace/ech-cover/plain-control）
docs/boringssl-scripts/bs_cross_build_st.sh            # 单线程宏 + fPIC 库构建（build-nx-st）
docs/boringssl-scripts/ch_dump_server.py               # ClientHello 抓取/解析服务器（PC）
docs/boringssl-scripts/bs_ch_reference.sh              # PC 参照指纹采集
```

复跑：`wsl.exe --exec bash scripts/build_ech_probe.sh` → `./scripts/test_ech_probe.ps1`（Eden sdmc 需常驻 `ech-probe-notimeout.txt`；ECL 过期时向 `ech.txt` 写入新 base64，或改探针内置默认值）。

### 5. 边界与遗留

1. **本报告结论覆盖 Eden（宿主网络）路径**；真机复验仍待做（阶段 1 预估 1.5–2 人日已用掉大部分在适配点排查上，真机侧预期主要是部署与观察，风险已收敛）。
2. 证书校验为 VERIFY_NONE（与现有 `curl_http` 一致）；阶段 3 接入时对 ECH 路由补 CA bundle（romfs 已有 cacert.pem）或 pin CF 链。
3. GFW 规则持续漂移风险不变：探针明文对照仍 RST（封锁在效），ECH 通过为当前时点结论；阶段 3 必须保留「ECH→镜像→直连」降级链与档位开关。
4. GREASE ECH 被封（外层 SNI 为明文目标域）——降级路径中不要依赖 GREASE。
5. `ech-grease`/`fp-capture` 为诊断项，不进 ps1 断言。

---

## 阶段 2+3 实施报告（2026-12-14，主应用集成）—— ECH 档接入 KazumiNX ✅

> 阶段 1 探针验证通过后同日完成：ECH-only 下载器（阶段 2）+ 主应用接入（阶段 3）。新增/修改：`src/core/ech_client.{hpp,cpp}`、`src/core/ech_shims.c`、`src/core/image_accel.hpp`（第三档）、`src/core/bangumi.cpp`（候选顺序）、`src/view/image_loader.cpp`（ECH 直传 + 回退）、`src/pages/main_activity.cpp`（三档循环）、`CMakeLists.txt`（BoringSSL 链接 + 封面默认 ON）、`tests/{test_core.cpp, ui_replay.cpp}`、`scripts/test_eden.ps1`（退出码防御）。

### 1. 架构

```
ImageLoader 单工作线程（唯一 BoringSSL 使用线程，与库的单线程宏同口径）
  └─ downloadImage(url)
       ├─ 档位=ech 且 eligibleHost（lain.bgm.tv / api.bgm.tv）
       │    └─ EchClient::get：钉死 CF IP(172.67.134.140→104.21.6.61) + ECH 握手
       │         + GET + chunked 解包；romfs cacert.pem 可加载时做证书校验
       │         （SSL_set1_host 主机名校验；ECH 被拒时内置校验器自动换公钥名）
       └─ 失败 → 既有 curl 镜像/直连回退链（候选顺序：ECH 原始 URL → i0.wp → wsrv → weserv → 原始）
ECL 来源：sdmc ech.txt 覆盖 → alidns DoH JSON（curl 系统 TLS，境内可达）→ 内置默认（2026-12-14 值）
超时：全链路 select() + 单调钟 deadline（不用 SO_*TIMEO，规避 Eden bsd 缺陷，两平台通用）
fixture 构建：ech_client 编译为离线桩（恒失败快速回退），不链 BoringSSL，保证回放确定性
```

### 2. 验收结果

| 场景 | 结果 |
|---|---|
| 在线包 + ECH 档 + 封面（build 133231/133551） | **ech route ok ×7+**（58341/42327/50705/52229/54472/50656/61358B，`ech_accepted=1`），PASS restored、PASS 20 shoulder switches，纹理 0（16/133231-222） |
| 在线包 -Feature 02 断言（141037 前） | Navigation passed. Texture errors: 0 |
| fixtures 全量回放 -Feature 12 -Covers（134105） | PASS theme and poster grid、三档切换×3 净零、封面证据断言、纹理 0 |
| 宿主单测 | ECH 档候选顺序/去重断言通过（100%） |

体积：NRO 27M（无 BoringSSL）→ 29M（含 ssl+crypto），符合 1.5–2.5MB 预估。

### 3. 集成期发现与修复

1. **`kazumi_core` 缺 `__SWITCH__`（预存缺陷，本次修复）**：kazumi_core 目标创建于 borealis 工具链 include 之前，未拿到工具链定义——core 内所有 `__SWITCH__` 代码块被静默编译成空桩：curl_http 的 proxy.txt 读取、dandanplay_source 的 sdmc 凭证读取从未在 Switch 上生效过（strings 验证 .o 内无 proxy.txt 字符串）。已在 CMakeLists 显式 `target_compile_definitions(kazumi_core PUBLIC __SWITCH__)` 修复，两个既有功能随之激活。
2. **Eden sdmc 残留 proxy.txt 激活代理**：代理修复后，Eden sdmc 遗留的 `proxy.txt`（127.0.0.1:7897）把 API 请求全部导向拒绝连接。删除该文件（真机用户按需配置，行为正确）。
3. **build-switch 旧 CMakeCache 覆盖 option 默认值**：`option()` 不覆盖既有缓存项——改 KAZUMINX_ENABLE_COVERS 默认值后必须删缓存重配置，否则封面仍编译为关闭（曾据此误判回放失败为档位问题）。
4. **PS 5.1 ExitCode 偶发 null**：test_eden.ps1 在 HasExited=true 时读 ExitCode 得 null（同包手动运行 exit=0，两次复现）；退出码断言改防御式，null 时交由日志断言（Detail opened / PASS restored / 20 shoulders / 无 FAIL）判定。
5. **CMake 链接条件化**：fixtures 构建不链 ssl/crypto（离线桩无符号引用），`target_link_libraries` 与 `target_link_directories` 同步条件化。

### 4. 边界与遗留

1. **真机复验**（部署 + 观察日志）：Eden 已验证的路径（ECH 握手、CA 校验、回退链）在真机上预期一致；真机 SO_*TIMEO 可用但 ECH 路径统一用 select()，无需平台分支。
2. ECH 失败的回退依赖 curl 路径（镜像/直连）——明文 lain.bgm.tv 被 GFW 封死（TCP 超时/DNS 污染），实际回退有效路径是 i0.wp.com 镜像（今日实测可用的唯一非 ECH 路由）。
3. DoH 刷新失败（如 alidns 不可达）自动落内置默认 ECL；CF 更换 ECHConfigList 后需更新（sdmc ech.txt 可热更，无需重编译）。
4. GFW 规则漂移风险不变：ECH→镜像→直连三档 + 运行时切换即降级链。
5. 探针（tests/ech_probe）保留作为独立诊断工具：`sdmc:/switch/KazumiNX/ech-probe-notimeout.txt` 需常驻（Eden）。
