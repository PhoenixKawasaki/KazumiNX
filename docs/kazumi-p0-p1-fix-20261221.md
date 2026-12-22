# KazumiNX P0–P1 修复记录（2026-12-21 10:46–11:28）

基于 `docs/kazumi-emulator-audit-20261221.md` 的真实番剧/真实网络 Eden 审计结果。
测试番剧：《学生会也有洞！》Bangumi `554779`；真实源 Fantuan / blbl / cyfz / DM84 等。
证据目录：`build-logs/p01-fix-20261221/`。

## 修复内容

### P0-1 自动选源播放失败后自动换源

- `PlayRequest` 新增一次性的 `onPlaybackFailed` 回调（`src/pages/player_activity.hpp`）。
- Player `updateOsd` 检测 `mpv playback error` 且尚未有播放进度（`timePos<=0.5`）：记录
  `Player auto fallback subject=... ep=... error=-13`，通过 `brls::sync` pop 当前 Player 并通知 Detail 继续解析下一候选。
- `DetailActivity::playEpisode` 的解析循环抽到 `resolvePlaybackCandidates(item, previousStatus, sharedPlan, startIndex)`：
  - 成功的候选附带剩余候选的失败回调；失败后自动从 `attempt+1` 继续，同集同一 episodeIndex。
  - 所有候选都失败时回详情显示取流失败；候选耗尽时最后一条不再自动弹，保留错误 OSD 给用户 B 返回。
  - 自动换源期间详情状态提示「当前线路无法播放，正在自动尝试下一条来源...」。
- 候选规划改为**跨源优先**：当前候选 → 每个其它合格源的第一条线路 → 当前规则其它线路 → 其它源剩余线路；
  上限由6提高到24，避免同一 CDN 的7条 Fantuan 线路耗尽预算。`tests/test_core.cpp` 更新顺序期望。
- **真实网络实测** `build-logs/p01-fix-20261221/run7-final-stabilized-prefetch/last-run.log`：
  - 设置首选 Fantuan（已知 mpv TLS 失败）后：
    - attempt1 Fantuan 第01集 → `Player auto fallback ... error=-13`
    - attempt2 blbl 第01集 → 同样自动失败
    - attempt3 cyfz 第1集 → 播放成功并持续到测试结束（保存进度19.6s）
  - 全程无用户按键换源，自动完成。之前需要 B 返回手动点 cyfz。
- 说明：没有试图绕过源站/修 FFmpeg TLS；修复的是选源可用性兜底。mpv 能打开的真实可用源仍正常。

### P0-2 / P1-1 DM84 动态播放源不再自动选中或耗时空转

- `KazumiRule` 新增 `staticVideoUnsupported`，从规则 JSON 的 `staticVideoUnsupported` 读取；
  `dm84.json`（`src/resources/rules/DM84.json`）设置 `"staticVideoUnsupported": true`（保留其剧集目录能力）。
- `RuleQueryResult.staticUnsupported` 透传；`rankEligibleRules`、`chooseAutoSource`（含 saved preferred）、
  fallback plan 跳过该标记；`resolvePlaybackCandidates` 仅对支持静态解析的规则生成候选。
- 用户仍可手动点 DM84 chip 浏览它解析出的真实分集；点集播放时会直接走其它正常源同集，不再对 DM84 的三条线路各等10秒。
- `DetailActivity::tryEarlyAutoPick` 不再为了已保存的 DM84 偏好等待其8秒搜索超时；`commitAutoChoice` early 选择后
  把未完成 slot 的 `Searching` 状态清成 `Idle`，避免其它源 chip 永久显示「搜索中」。
- **真实网络实测** `run3`/`run5`：保存 `preferred=DM84` 时
  `AutoSearch start ... preferred=DM84` → `AutoSearch selected rule=Fantuan ...`（不再选 DM84，也不再等 DM84）；
  后续自动回退 blbl → cyfz 播放成功。DM84 规则仍可 `RuleResult rule=DM84 ok=true roads=3`。
- 说明：这是对规则能力的显式标注，并不把其它规则一概当作动态源。若未来 DM84 提供可静态解析端点，可移除该标记。

### P1-2 弹幕多源并发加载 + 加载提示 + 有效候选预取

- `DanmakuSourceRegistry::mergeWith`（生产 `KAZUMINX_HAS_HTTP`）对每个 provider 并发 `std::thread` 加载，
  结果仍按源顺序合并/去重/排序；host 单测无 HTTP 时保持顺序调用便于 fake 测试确定性。
- `AnimekoDanmakuSource::fetchComments` 的 `/ani` 与 `/dandanplay` 改为各自独立 `CurlHttpClient` 并发请求。
- Player 的 `danmakuSource_` 初始值从「无」改为「加载中...」，OSD 显示 `弹幕：加载中...` 而不是误导的 `弹幕：无(0)`。
- `loadDanmakuAsync` 先等待2秒稳定窗口：坏候选（实测1.3–1.7s内 mpv报错被自动 pop）不会发起弹幕网络；
  有效候选在首帧前开始预取。日志新增 `Danmaku request start`、`Danmaku fetch begin`、`Danmaku loaded`。
- **真实网络实测 `run7`**：
  - 成功源 cyfz `Player opened 11:23:32.515` → `Danmaku request start ...32.515` →
    `Danmaku fetch begin ...34.517`（2s稳定窗口）→ `Danmaku loaded ...39.035 entries=6888 mode=0`。
    **从 Player opened 到首包约6.52秒；实际网络请求约4.52秒**（修复前审计为 Player opened→loaded 10.05–15.8s）。
  - Fantuan/blbl 失败候选都只有 request start，没有 `Danmaku fetch begin`，证明未浪费被丢弃 Player 的多源请求。
- 仍存在边界：真实视频首帧缓冲本身可能需数秒；若有效流前2秒内就失败则不会开始弹幕请求（符合预期）。

### P1-3 退出/切页不等待整轮 PlayResolve

- `TaskWorker::stopping_` 改 `std::atomic<bool>` 并公开 `isStopping()`。
- `resolvePlaybackCandidates` 每个候选前后检查 `alive` 与 `TaskWorker::isStopping()`；Detail 关闭（alive_=false）或主循环退出
  (TaskWorker::shutdown 设置 stopping) 时不再启动下一轮10秒超时请求。已在途的单个 socket 请求仍受它自己的超时上限约束，
  不能强杀 libcurl；本次修复的是审计 run4 中退出后还继续 attempt2/3、延长9.3秒的问题（现在最多等当前一次请求）。
- 弹幕稳定窗口也会检查 alive/stopping，退出不会被刚启动的弹幕加载无谓拖住。

### P1-4 日志页 ANSI + 真机空读

- `core/log_tail.hpp` 新增 `stripAnsiEscapes()`：剥除 `ESC[...m` 等 CSI 序列与孤立 ESC。
  `LogActivity::loadLogFile` 对读取内容做清理，页面与导出都不再显示控制码。
- vendored `third_party/borealis/library/include/borealis/core/logger.hpp`：原仅 `__MINGW32__` fflush，
  新增 `__SWITCH__` 也每次日志后 `fflush(logOut)`，让应用运行中从 SD 打开 last-run.log 能看到已写内容。
- **解锁 Eden 最终包视觉验证**：`build-logs/p01-fix-20261221/visual-final/004_log_ansi_fixed.png`：
  73行日志正常可读，`[INFO]`/`[DEBUG]` 不再带 `[0;34m`/`[0;32m`。单元测试 `stripAnsiEscapes` 通过。
- 真机端 flush 修复尚需下次 MTP 部署后验证读取非0字节（Eden 解锁后本来能读到内容）。

### P1-5 弹幕顶部避让 OSD + EOF 文案

- `DanmakuOverlay::draw` 新增 `topInset` 参数：顶部/底部同时裁剪 scissor、track 可用高度扣除上下 inset、
  绘制坐标加 topInset。`VideoView` 新增 `setDanmakuTopInset`；Player `setOsdShown(true)` 设
  `kDanmakuOsdTopInset=92`（底部仍152）。
- `pauseBadge_`：正常暂停仍显示 `▶‖ 已暂停`；`playbackFinished` 时改为 `■ 播放完毕`。OSD 文本仍
  「播放完毕 · 按 B 返回选集」。
- **最终包视觉验证**（截图在 `build-logs/p01-fix-20261221/visual-final/002_osd_final_top_inset.png`、
  `003_eof_final.png`，基于仅差最后弹幕预取时机的73BB包；最终40656仅调整P1-2预取，OSD代码相同）：
  - 播放到23:16时顶部 OSD 区域干净，无弹幕压在标题/统计之上；弹幕从OSD下方开始。
  - EOF `23:40 / 23:40`：顶部「播放完毕 · 按 B 返回选集」，底部黄色「■ 播放完毕」，不再显示「已暂停」；
    进程 Responding=True，无闪退。

## 验证与产物

- 主机单测：最终 `bash scripts/build_host.sh` **100% passed**；包含新的 fallback 顺序/动态源跳过/ANSI清理测试。
- 真实网络 LiveAudit replay（`tests/live_audit.cpp` + `--replay` 包）：
  - run7（最终代码）：首选 Fantuan → 自动失败 blbl → 自动成功 cyfz；首包6.52s；无死候选弹幕请求；exit0。
  - run5（最终前一构建）：首选 DM84 被跳过，自动 Fantuan→blbl→cyfz；同样成功。
- 严格离线 fixtures 回放：`build-logs/v0.4/05/20261221-112523-538`：
  **77 PASS / 0 FAIL / mpv shutdown done / 纹理错误0**。
- 最终发布产物：
  - `build-switch/KazumiNX.nro` **30,171,357 B**，
    SHA-256 `40656CB1ECB982C4C2036C0498C1A9E8229E86DAF6783DB855435AC890567DD0`
  - `build-switch/KazumiNX-fixtures.nro` 27,930,845 B，
    SHA-256 `B0F83896E37B1FA02079108D03FF3DC9319FC9B25533AD822A085FC6E4D25D4A`
  - `build-switch/KazumiNX-replay.nro` 30,175,453 B，
    SHA-256 `823965DE07A143283E8056AAAE9260B8634802C6F5AFDDCF7AFB1D07691011D8`
- **部署状态**：11:28 检查 `Shell.NameSpace(17)` 仍只有本机 C:/D:，MTP 未连接，**新包尚未写入 Switch**。
  连接后运行 `scripts/deploy_mtp.ps1` 并读回 SHA；真机端仍需复测：DM84偏好跳过/自动回退、弹幕首包、日志实时读取、EOF闪退是否完全消失。
- 测试后已恢复 AppData Eden 原始备份，无 Eden 进程遗留。

## 已知未覆盖/后续

- 本次按用户要求修 P0–P1；完整 UI 信息架构增强（BottomSheet、骨架屏、详情Tabs、播放器面板、触摸热区、硬件解码/防降亮度真机验收）仍属后续。
- mpv 对 Fantuan/blbl 的 TLS 失败本身未修，只做自动换到可用源；长期仍建议单独研究其 FFmpeg TLS 兼容性和源站可用性。
- 单个正在进行的网络请求无法即时强杀，退出最坏仍等该请求超时（至多约10s），但没有后续候选连发。
