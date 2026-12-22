# Animeko 核心体验 v1：自动选源、偏好记忆与取流降级（2026-12-20）

用户确认上一版包（`EDEE6A77…`）已通过真机测试。本轮在此基线上落地 Animeko 的入口体验：**打开详情页不再只查第一个规则源，而是并行查询所有可用规则，自动挑最可信的标题匹配并选中线路；失败时按排名自动换源。**

## 已落地

### 1. 标题匹配与同名/续季保护（`src/core/source_selector.*`）

- 归一化：ASCII 大小写、全/半角标点、CJK 标点、空格、`·`/`・` 等分隔符；中文数字季号折叠（`第二季` = `第2季`）。
- 同时用 Bangumi 的 `nameCn` 与原始 `name` 匹配站点返回标题（中/英文标题双别名）。
- 三档：`Exact`（归一化后完全相等，100 分）→ `Fuzzy`（包含或高相似度 LCS，50–89 分）→ `None`。
- **续季/版本保护**：识别 `第N季`、`Season N`、`Part N`、`第N部分/期`、OVA/OAD/剧场版/特别篇/总集篇/番外/前后篇。候选标题带有查询未带的季/版本标记，或两边季/版本标记不同，则 `seasonConflict=true`，不会自动选择。例：查《葬送的芙莉莲》时优先精确命中；只有《葬送的芙莉莲 第二季》时报告“仅找到不同季度/版本”，宁可不出结果也不自动播错季。`第一季/第一部分` 视为基名默认，不算冲突。
- 每规则搜索结果按标题得分选最佳 hit，而不是取第一个或只认完整字符串相等；完全相等仍优先于搜索原始排序。

### 2. 多规则自动检索与自动选源（`pages/detail_activity.*`）

- 详情页启动时对全部非反爬规则**并行检索**（4 个工作线程，每条请求 8 秒超时，独立 `CurlHttpClient`/`RuleEngine`）。`LMM`、`mutefun` 的 `antiCrawler` 规则直接标记不可用并跳过，不阻塞其他源。上一版只查 `rules_[0]`。
- 每条规则显示状态标签：`搜索中` / `精确` / `近似` / `不可用`。14 个规则 chip 改为每行 3 个的换行布局（原来单行 14 个会超出屏幕）。
- **精确匹配快速选择**：首个可用精确匹配（或已记住的源）立即提交并显示线路，不等慢源；模糊候选则等待所有规则完成后再按分数选，避免先到先得选错标题。
- 排名：仅 `ok()`（搜索成功、标题可用、线路非空）且 `!seasonConflict`；`Exact` 优先于 `Fuzzy`，同档按得分降序，同分按规则原始顺序稳定排序。
- **每番剧手动源偏好**：`LocalStore` 新增 `preferredRules`（`store.json` 字段 `preferredRules: {"400602":"mgnacg"}`）。用户点某个规则 chip 后保存为偏好并立即查询；下次打开同一番剧优先等该源，若该源可用则即使其他源分数更高也选它（Animeko 的偏好 Web 源优先语义），该源失败才回退排名。
- 手动点选会设 `manualOverride` 并阻止自动结果覆盖用户选择；再次自动选源（“重新搜索”）递增 generation，旧任务的回调全部丢弃；页面销毁通过 `alive_` 拦截。
- 自动选择**不写入**用户偏好（与 Animeko SAVE-01 一致）：只有手动点源才更新 `preferredRules`。
- 失败文案不再原样泄露底层错误：如“仅找到不同季度/版本：…”、“未找到标题匹配的结果（最接近：…）”、“线路获取失败：…”。

### 3. 取流阶段的自动换源（解析失败时）

`playEpisode` 不再只试当前线路：`buildEpisodeFallbackPlan()` 生成最多 6 条尝试计划：

1. 当前线路的当前剧集；
2. 同一规则的其他线路中同集序号（`episode.index` 相同）的条目；
3. 其他可用的自动匹配规则按排名（精确优先→得分）逐条取同集序号的条目。

按 `playUrl` 去重。每条尝试用 `StaticHtmlResolver` 取流，失败记 `PlayResolve failed … attempt=n` 并继续下一条；成功记 `PlayResolve ok … fallback=yes` 后进入 `PlayerActivity`，历史记录使用实际成功源的集名/集号。状态栏在开始解析时显示“失败自动换源，备选 N 条”。

> 边界：这是**取流解析阶段**的换源（比如 mgnacg 播放页 404、当前规则解不出 m3u8）。播放器已开始播放后的 mpv 错误/卡顿自动换源尚未接入。

### 4. 附带修复：带路径 baseURL 的 URL 解析

`RuleEngine::resolveUrl` 原来把 `baseURL=https://www.mgnacg.com/media/` + `/media/bangumi/1` 拼成 `/media/media/...`。现按 HTTP(S) origin + 目录解析：根相对 href 回到 origin，`bangumi/1` 相对保留 `/media/` 目录，`?`/`#` 相对正确保留路径。修复影响带路径前缀的规则（mgnacg 等）的剧集页 URL。

## 文件

- 新增：`src/core/source_selector.hpp`、`src/core/source_selector.cpp`（纯核心、可主机单测）
- 修改：`src/pages/detail_activity.hpp/.cpp`（并行自动检索、早选、偏好、取流降级）、`src/core/store.hpp/.cpp`（`preferredRules` 存储）、`src/core/rule_engine.*`（超时 setter、resolveUrl）、`tests/test_core.cpp`、`tests/fixture_http.cpp`、`scripts/test_eden.ps1`、`CMakeLists.txt`

## 验证

| 验证 | 结果 |
|---|---|
| 主机单测 `wsl.exe --exec bash scripts/build_host.sh` | 全部通过。新增用例：标题归一化/中英文别名/续季冲突/`第二季`≡`第2季`/模糊阈值；规则排名与稳定 tie-break；偏好源优先（即使分数更低）、失败/缺失回退；`queryRuleForSubject`（错误季结果排前时仍选正确季→取线路）；取流降级计划顺序/集序号/去重/上限；带路径 baseURL 解析；`preferredRules` JSON 往返。 |
| Switch 发布包交叉编译 | 成功，`build-switch/KazumiNX.nro` 29,659,325 B，SHA-256 **`FD8346B649F4103ED7396B396477CA834D557A8EAC27348192DBD0A7975A8995`**（2026-12-20 01:28，含删除测试播放流） |
| Eden 离线 fixtures 回放（`test_eden.ps1 -Package build-switch/KazumiNX-fixtures.nro -Feature 02 -Runs 1 -Covers`） | 通过（`build-logs/v0.4/02/20261220-012857-111/`）：PASS restored subject-902、PASS 20 shoulder switches、PASS theme and poster grid、纹理错误 0。日志：`AutoSearch start subject-902 rules=14 usable=12 preferred=none` → `RuleResult rule=mgnacg ok=true title="有效图片" score=100 roads=1` → `AutoSearch selected rule=mgnacg title="有效图片" match=exact score=100 roads=1` → `AutoSearch commit early=yes rule=mgnacg`。fixture 故意先返回“有效图片 第二季”（id 111）再返回精确“有效图片”（id 982），证明自动选源靠匹配而非顺序。script 已加入该断言。subject-905 只有“第二季”时日志为 `未找到标题匹配的结果` / `AutoSearch no eligible rule`，应用仍正常返回列表。 |

### 追加清理：删除测试播放流（2026-12-20）

- 删除「我的」页测试构建中的「播放测试流 (1080p HLS + NanoVG 弹幕)」行、`readPlayTxtOrDefault()` 与默认测试流常量。
- 删除详情页「试播 (+ 本作弹幕)」按钮、`readPlayTxtOrFallback()`、`kFallbackStream` 测试流地址。
- 删除启动时读取 `autoplay.txt` 自动进入 `PlayerActivity` 的测试播放注入；`play.txt` 不再被任何代码读取。
- 保留 `start_detail.txt`（只用于直达详情页验收）和 `cache_walk.txt`（封面缓存走查）；正常播放入口仅为自动选源→选集→取流。
- 源码检索确认无 `试播`、`播放测试流`、`test-streams.mux.dev`、`play.txt`、`autoplay.txt` 引用；重建发布包并重跑 Eden 离线 fixtures（`20261220-012857-111`）通过，纹理 0。
**未验证/注意**：新包（`FD8346B6…`）是这轮新增代码后的 NRO，尚未真机复测；离线 fixture 的取流/播放器路径未覆盖 `PlayResolve` 降级（主机单测覆盖计划构建，真实网络下旧探针已验证 cyfz→m3u8，但自动换源的真实失败场景还需真机/真网验收）。第一次 Eden 回放曾遇到已知的列表异步回填偶发焦点竞态（`20261220-011325-640`），重跑通过，非本轮逻辑引入；该历史缺陷仍应单独跟踪。

## 仍缺（下一阶段）

- [ ] **真机复测当前 NRO**：验证详情页自动检索 UI、14 源换行、自动选中线路、手动切源与重启后偏好恢复（`preferredRules`）。
- [ ] 运行期规则订阅更新（index.json 镜像回拉、校验、落盘、内置回退）；反爬 WebView/Cookie。
- [ ] 播放中 mpv 错误/卡顿自动换源（当前只有取流解析失败换源）；黑名单上次失败源。
- [ ] tier 质量分级/学习：目前精确匹配后“先完成者”优先，没有用户可配置的源 tier；自动选源成功后未记忆源或线路质量，只记手动偏好。
- [ ] 集号智能匹配：还没有 Bangumi `ep/sort`、拆分季季内序号、特别篇/OAD 的自动集选择（当前用户仍需手动点集，换源按同一 `episode.index`）。
- [ ] 记住上次成功线路/偏好线路，并按线路记录失败历史。
