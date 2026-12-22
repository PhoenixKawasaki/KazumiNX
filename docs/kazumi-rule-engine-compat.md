# Kazumi 自定义规则兼容与 Animeko 目标差距（2026-12-20）

目标：完全融入 Kazumi 自定义规则，复刻 Animeko 的在线番剧源能力。本文记录当前做到哪里、证据是什么、还差什么。

> 2026-12-20 第二轮：在用户确认上一版真机通过后，已落地 Animeko 自动选源 v1（多规则并行检索、标题/续季匹配、偏好源记忆、取流失败换源），见 `docs/animeko-core-source-selection.md`；本文 B 节勾选状态已同步。

## 一句话结论

v0.4 客户端底座已完成大半（导航、推荐网格、封面/缓存/ECH、OSD、弹幕等），但“完全复刻 Animeko”仍在早期：**本轮完成了 Kazumi 现行规则的入口兼容（API 9/10 规则可解析、可请求、可取线路），离多源自动选源、失败换源、稳定播放还有明显距离**。尚未在 Switch 真机上验收本轮的规则改动。

## 上游规则盘点（2026-12-20 快照）

官方仓库 `Predidit/KazumiRules`（本次从可达的 GitCode 官方镜像 `raw.gitcode.com/gh_mirrors/ka/KazumiRules/raw/main/` 拉取）目录共 **14 条**：

| 形态 | 数量 | 规则 |
|---|---:|---|
| XPath 搜索 + XPath 章节 | 8 | 7sefun、AGE、blbl、DM84、Fantuan、LMM、mutefun、xzh |
| API 搜索 + XPath 章节 | 3 | dalvdm、mgnacg、moonci |
| API 搜索 + API 章节 | 3 | cyfz（delimited）、giriGiriLove（delimited）、zakoway（nested） |

- 6 条使用 `searchMode=api`，3 条使用 `chapterMode=api`；**旧的 XPath-only 引擎会直接拒绝这 6 条 API 搜索规则**（它们的 `searchURL` 为空）。
- `LMM`、`mutefun` 的 `antiCrawlerConfig.enabled=true`，需要验证码/WebView；当前 Switch 端无此环境，只能明确提示跳过。
- 改动前仓库自带的 `src/resources/rules/` 只有 `AGE.json`、`akianime.json`、`MXdm.json` 三条；其中 `akianime`、`MXdm` 已不在上游当前目录中。这是此前“内置规则”名不副实的直接原因。
- 本轮已把内置快照替换为上述 14 条（附 `index.json` 清单与 `README.md` 说明）；`CMakeLists.txt` 打包前清空 `romfs/rules`，修复 `copy_directory` 不删旧文件导致下线的 MXdm/akianime 残留被打进 NRO 的问题。

## 本轮落地（2026-12-20）

改动文件：`src/core/rule_engine.hpp/.cpp`、`src/core/resolver.cpp`、`src/resources/rules/*`、`CMakeLists.txt`、`tests/test_core.cpp`。

1. **规则模型扩展到 Kazumi API 9/10 字段**：`searchMode`、`chapterMode`、`searchApiConfig`、`chapterApiConfig`（nested/delimited、变量、`episodePage`）、`ApiRequestConfig`（method/url/headers/query/bodyType/body）、`sourceTemplate`、`referer`、`antiCrawlerConfig`。
2. **API 模式请求执行**：`@keyword`/`@source`/`@episodeNumber`/`@roadNumber` 等模板变量；GET query、POST JSON/form body；Content-Type、Referer；未知变量报错。
3. **受限 JSONPath**：`$`、`.key`、`['key']`、`[n]`、`[*]`，覆盖上游当前规则与 `RestrictedJsonPath` 的语法范围。
4. **API 搜索/章节解析**：`listPath/namePath/sourcePath`；nested 与 delimited 两种章节；`episodePage` URL 模板 + query 合并/覆盖；章节变量；`sourceTemplate` 与混合模式（API 搜索 + XPath 章节）。
5. **XPath 子集补强**：同一节点多个谓词（如 `[starts-with(@id,'playlist')][contains(@class,'lists-box')]`）、`starts-with`、`@attr='v'`、`text()='v'`、`|` 并集、`.` 自身（搜索链接取 href）、`text()` 终结；`//div[2]` 改为“每个父节点下的第 2 个 div”，此前是“全文档第 2 个”，会错选真实站点。不支持的轴/谓词让该步不匹配而不是放宽成错误结果。
6. **取流修复**：MacCMS `player_aaaa` 的 `encrypt=1` 时 `url` 是百分号编码（如 `%68%74%74%70%73...`），旧 `StaticHtmlResolver` 识别不到 `.m3u8`；已先解码再识别。这打通了 cyfz 的真实播放页到 m3u8。
7. **规则文件自动发现保持不变**：`sdmc:/switch/KazumiNX/rules/*.json` 优先级内容与 `romfs:/rules/*.json` 一起加载；用户仍可手动放自定义规则。`index.json` 是目录清单，解析时被安全跳过。

## 验证证据

| 验证 | 结果 | 记录 |
|---|---|---|
| 主机单测 `wsl.exe --exec bash scripts/build_host.sh` | 通过（1/1 ctest）。新增覆盖：API 搜索（GET query 编码）、delimited 章节 + episodePage、POST JSON 搜索 + nested 章节、sourceTemplate 混合模式、非法 JSONPath、XPath 多谓词/starts-with/并集/自身/位置语义、加密 player_aaaa、内置 14 条全部可解析 | 本次会话运行输出；用例在 `tests/test_core.cpp` |
| Switch 发布包交叉编译 `wsl.exe --exec bash scripts/build_switch.sh` | 成功，`build-switch/KazumiNX.nro` 29,581,501 B，SHA-256 `EDEE6A7724BE1B3DCA0B1FAD1AEAF6A1FD8456A8607179BE2BA1BEDF19C967B7`，romfs 仅含 14 条规则 + index/README | 本次会话输出 |
| Eden 离线 fixtures 回放（内容变动后回归）`scripts/test_eden.ps1 -Package build-switch/KazumiNX-fixtures.nro -Feature 02 -Runs 1 -Covers` | 通过：PASS restored subject-902、PASS 20 shoulder switches、PASS theme and poster grid，纹理错误 0。日志显示详情页首条规则变为 `7sefun`，其 `搜索页 unmapped offline request` 是离线 fixture 的预期行为 | `build-logs/v0.4/02/20261220-005328-486/` |
| 真实网络 host 探针（WSL + libcurl，`build-logs/rule-audit/live_probe.cpp`） | **cyfz 全链路通过**：搜索 2 命中 → 3 条线路 × 10 集 → 第 1 集播放页解出 `https://ossvod.manzhanw.top/.../01.m3u8` → curl 该 m3u8 返回 HTTP 200 / 28,936 B。**mgnacg**：搜索 2 命中 → 5 条线路 × 10 集；但首集播放页静态解析返回 HTTP 404（取流未通过）。**AGE**：搜索 2 命中（真实 HTML/XPath）；详情页 TCP 超时，线路未验。其余规则未逐一联网验证 | `build-logs/rule-audit/live-probe-result.txt`（Git 忽略） |

说明：以上真实网络结果在当前 PC/WSL 网络得到，**不能替代 Switch 真机联网验收**；Eden 离线回放只证明 UI 回归不被规则快照改动破坏。

## 距目标的缺口（下一阶段要做的）

### A. Kazumi 自定义规则“完全融入”

- [ ] 运行期规则订阅/更新：目前只有构建期内置快照 + 手动 SD 规则，没有像 Kazumi 那样从目录 `index.json` 拉取、三镜像回退、校验后落盘、保留内置回退。
- [ ] 反爬验证码/WebView 流程（LMM、mutefun 等）与 Cookie 持久化；当前直接拒绝 `antiCrawler` 规则，无 cookie jar。
- [x] 现行 API 9/10 规则的主要声明式字段（见上）。
- [ ] 播放地址解析覆盖面：目前只有 `player_aaaa` + HTML 扫描 `.m3u8/.mp4`；mgnacg 取流 404、部分站点需 JS/专用解析器、AGE 网络不稳，说明“搜到不等于能播”。需要按站点补解析器或 WebView 回退，并抓包定位 mgnacg。
- [~] 多线路/多规则自动降级：2026-12-20 第二轮已做取流解析阶段换源（当前集 → 同规则其他线路 → 其他可用规则按排名，最多 6 条，见 docs/animeko-core-source-selection.md）；播放中 mpv 错误换源未做。规则选择阶段的错误已转成友好文案（续季冲突/标题不匹配/线路失败），底层规则错误仍会进日志。
- [ ] 规则校验/编辑/导入管理界面（当前仅扫描 SD 文件）。

### B. Animeko 式选源体验（v1 已落地一部分，2026-12-20 第二轮）

- [~] 自动选源 v1 已落地：并行查询全部非反爬规则、标题归一化/中英文别名、精确/模糊分档、续季冲突拒绝、精确匹配快速选择、模糊全量后按分排名、手动选源写每番剧 `preferredRules` 偏好并优先回退。详见 `docs/animeko-core-source-selection.md`。
- [ ] 规则质量分级 `tier`、用户可调控件、持久化学习上次成功源（现在只记手动源；精确匹配首批完成者优先，无 tier）。
- [ ] 剧集集号匹配（ep/sort/季内序号、拆分季、特别篇）、标题规范化/繁体简体/别名匹配。
- [~] 取流解析失败自动换源已实现（`buildEpisodeFallbackPlan` + `PlayResolve … fallback=yes`）；播放中 mpv 错误/卡顿自动换源、失败源黑名单尚未实现。
- [ ] 多服务器/域名地址池的粘性重试（bangumi API、规则仓库、弹幕 API 各自维护）。
- [ ] Bangumi 账号登录、收藏/进度同步、历史续播完善。
- [ ] 弹幕凭证注册配置等既有待办。

### C. v0.4 底座未完成项（见 `docs/v0.4-plan.md`）

- 07 列表加载与重试、09 时间表逐日、10 触控、11 发布候选 10 轮；UI/UX P0 五项（评分格式、规则错误友好化、OSD 调试参数、B 退出确认+续播、底部弹幕避让）；真机 P0（手柄/触控/硬解/休眠）与真机联网验证。

## 建议推进顺序

1. 把本轮发布包装上真机（或至少 Eden 真实网络）验证 14 条内置规则的实际可用条数，记录每条失败阶段（搜索/线路/取流）。
2. 做规则管理最小闭环：启动加载内置 → 尝试镜像拉 `index.json` 校验版本 → 下规则到 SD → 失败回退内置；跳过 antiCrawler。
3. 按真机结果做取流器矩阵：先修 mgnacg 类播放页，再考虑统一 WebView/JS 提取；这是“规则能播”的关键。
4. 才进入 Animeko 专长的自动选源（tier、集号匹配、失败换源），否则只是“能选多个规则”而非“会自动选对规则”。
5. 并行清 v0.4 的 07/09/10/11 与 UI/UX P0，保持可发布基线。
