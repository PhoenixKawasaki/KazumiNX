# KazumiNX 真实番剧 / 真实网络 Eden 细测审计（2026-12-21 10:09–10:26）

被测包：`build-switch/KazumiNX.nro` 30,105,789 B，
SHA-256 `338CAA0338F6137169CA7DDF0611AC7C5B873A1CDA91357A012578521AB55017`。
测试对象为真实热门《学生会也有洞！》（Bangumi subject-554779，真实封面/详情/线路/弹幕/视频流）。
证据目录：`build-logs/audit-20261221/`。以前轮 Switch 真机 MTP 拉回日志
`build-logs/switch-real-20261221/` 交叉核对。

## 测试方法

Windows 桌面被锁屏（LogonUI）挡住，无法用系统键鼠注入驱动 Eden GUI；CUA 对 Eden 的访问审批超时。
因此新增 `tests/live_audit.cpp`（仅 `--replay` 测试构建，KAZUMINX_UI_TEST=ON/FIXTURES=OFF）：
从 `sdmc:/switch/KazumiNX/audit_keys.txt` 读取 `W/P/Q` 脚本，在 Eden UI 线程调用与真实手柄相同的
`Application::onControllerButtonPressed`，由 `eden-cli.exe` 运行真实 release 代码与真实网络（无任何 HTTP mock）。
每个场景单独重置 `store.json`，复制 `last-run.log` 后分析。release 包与 fixtures 不包含该脚本。
还原了测试前的 AppData Eden 状态。

说明：该方式能真实验证网络、路由、播放、mpv、弹幕与日志；不能替代屏幕像素截图检查
（锁屏挡住了 GDI CopyFromScreen），也不等于真机手柄/触摸/硬件解码验收。

## 一、本轮真实复测：已确认修复 / 正常项

### DM84 点第 5 集播第 7 集 → 已修复（真实网络链路复测）

`run7-live-dm84-ep5-lowlatency/`：

- 预置偏好 DM84；`AutoSearch selected rule=DM84 ... roads=3`（10:23:59.357）。
- LiveAudit 逐次 RIGHT/DOWN/LEFT 后焦点依次 `episode-1` → `episode-2` → `episode-3` → `episode-4` → `episode-5`（10:24:16–21），证明界面已按 1..N 升序。
- 实际按 A 于 `episode-5`（10:24:22.305）：
  - `PlayResolve failed rule=DM84 episode="5" attempt=1 error=no static m3u8/mp4 found in episode page`
  - attempt=2 TLS timeout；attempt=3 `no static m3u8/mp4 found`
  - `PlayResolve ok rule=Fantuan episode="第05集" attempt=4 fallback=yes`
  - `Player opened subject=554779 ep=5`
- `store.json` 历史记录为 `episode=5, episodeTitle=第05集`（不再是7）。
- 结论：集号错位根因与修复被真实链路确认。**注意下一步播放仍被下方 TLS 问题阻断。**

### 真实 cyfz 播放到结束附近：未复现播放完毕闪退

`run3-live-playback-eof-cyfz/`：

- 预置偏好 cyfz，`AutoSearch selected rule=cyfz ... roads=3`。
- `PlayResolve ok rule=cyfz episode="第1集" attempt=1 fallback=no`；`Player opened ep=1`；
  `Player resume subject-554779 ep=1 from 1392.0s`（片长23:40=1420s，离结尾约28s）。
- 无 `mpv playback error`；到预期 EOF 时间之后（10:16:43 左右）应用仍存活：
  10:16:48 LiveAudit 按 DOWN → `Player volume 90` 正常写入；
  10:16:54–56 按 A/B/B 后 `Player closing` → `Player closed` → `Progress saved pos=0.0`（接近结束归零逻辑）→ `Top activity deleted`；
  10:16:59 退出，Eden exit code 0，无 panic/terminate。
- 结论：`keep-open=yes` 后真实流临近/到达结尾未闪退，退出播放正常。仍未在实体 Switch 上验证此前用户报告的闪退是否完全消失。

### Animeko + 中转多源弹幕真实加载成功

`run3-live-playback-eof-cyfz/last-run.log`：

```text
10:16:14.739 Player opened subject=554779 ep=1
10:16:24.787 Danmaku loaded source=合并·弹弹play中转+Animeko entries=6887 mode=0
```

- 默认 mode0 在真实网络合并了弹弹play中转与 Animeko（ANIMEKO 官方池 + 服务端聚合 dandanplay 池），共 **6887** 条去重后弹幕。
- 本地转换器已处理繁简；媒体播放继续正常，无 panic。
- `run8-live-search/`：真实搜索 `葬送的芙莉莲` 经 ECH POST HTTP 200 bytes=29190，`ok: 5 items`，搜索正常。

## 二、仍然存在的问题（按严重程度）

### P0-1 自动选源可能选中无法播放的源，且播放失败后不会自动换源

- `run2-live-autosource-fantuan-fail/`（默认无偏好，preferred=none）：
  `AutoSearch selected rule=Fantuan` → 点第1集 → `PlayResolve ok rule=Fantuan episode="第1集"` →
  `Player opened ep=1` → `mpv:ffmpeg tls: A fatal alert message ...` →
  `Failed to open https://v.fengbao14.com/video/xueshenghuiyeyoudong/4239d404b667/index.m3u8` →
  `mpv playback error: loading failed`。
- `run7-live-dm84-ep5-lowlatency/`：DM84 回退 Fantuan 第05集后同样 TLS fatal alert / loading failed。
- 同一环境手动/偏好 `cyfz` 的 `run3` 真实播放成功并接近 EOF。
- 结论：**自动选源仅按规则搜索结果的速度/匹配分数，未验证 URL 是否真的能播放；播放器失败后也不尝试下一候选源。**
  新用户很可能自动选中 Fantuan/blbl/DM84→Fantuan 后看到播放失败。需要：候选的可播放探测或 mpv 加载失败后自动 next-source；或记录源可用性并优先可用源。仅提高超时不够。
- 附带：黑名单/切换源的可用性差异（cyfz 可播，Fantuan/blbl 的 HTTPS 在 mpv 中收到 TLS fatal alert；Windows curl 同 URL可下载）依旧存在，属于设备端 mpv/FFmpeg TLS 兼容或源站策略问题。

### P0-2 DM84 实际无法产出视频，选集回退前有 10–30 秒级等待

- 真机旧日志与 `run7`：DM84 三条线路尝试中两次 `no static m3u8/mp4 found in episode page`，一次 TLS timeout(10s)。
  10:24:22.305 点击 → 10:24:35.797 才 fallback 成功（约13.5秒）。用户会觉得「点了没反应」。
- `run4` 点 DM84 第4集时三次解析耗时约30秒（10:18:20.769 → 10:18:51.934）。
- DM84 播放页需要 JS/WebView，静态解析器不属于其可用播放路径。建议把 DM84 作为「仅剧集目录/需要 WebView」源，或在候选规划中直接跳过它，不要每条线路各超时10秒。

### P1-1 DM84 上游不稳定 + 自动检索 8 秒超时，导致偏好源被跳过

- `run5`：`AutoSearch start ... preferred=DM84` 后 `RuleResult rule=DM84 ok=false ... TCP timeout ... 8001ms`（10:20:06.285）。
- `run6`：同样 `HTTP timeout: ... 8000 milliseconds`（10:21:51.595）。
- `run4/run7`：DM84 在约7秒内成功（10:23:59.342）。
- 同一天 4 次自动检索中 2 次 DM84 超时。超时后即使已保存偏好 DM84，`AutoSearch selected rule=Fantuan`，用户偏好被静默忽略。
  建议：为偏好源提供单独更长超时/重试或保留选择提示；并区分「源不可达」与「无结果」。

### P1-2 合并弹幕首包延迟约 10–12 秒

- `run3`：Player opened 10:16:14.739 → `Danmaku loaded ... entries=6887` 10:16:24.787（**10.05s**）。
- `run5`：Player opened 10:20:18.706 → Danmaku loaded 10:20:30.769（约12.06s）。
- 多源在 `DanmakuSourceRegistry::mergeWith` 中顺序串行（弹弹play中转 + Animeko 的 /ani + 1.1MB 的 /dandanplay），期间播放器无弹幕。
  建议并发请求各源/先到先显示增量合并/本地缓存；至少不要等全部完成才 setEntries。
- 另：OSD 多源名 `合并·弹弹play中转+Animeko(6887)` 较长；锁屏无法截图检查是否挤压/截断，需解锁后视觉验收。

### P1-3 退出时后台还在取流会拖延退出

- `run4`：10:18:42.652 `[LiveAudit] step=16 quit`（已按 B 两次退到热门/退出）后，
  PlayResolve 仍继续到 10:18:50.782 failure、10:18:51.934 ok；进程直到这些任务完成后才退出。
- 原因：PlayResolve 在线程池中无法取消网络请求，主线程 `TaskWorker::shutdown()` 需 join 运行中任务。
  退到其它页面也会后台继续弹“解析成功/失败”。建议为取流加 `alive`/取消标记与短超时，切页/退出不等待整轮候选。

### P1-4 日志页在运行中读取为空，且显示原始 ANSI 转义码

- Switch 真机拉回日志（`build-logs/switch-real-20261221/last-run.log`）：
  07:06:48 `Log page opened bytes=0`、`Log filter result level=0 bytes=0`、`Log status lines=0 limit=120`；
  07:06:51 再过滤仍 bytes=0。此时同一文件已有大量启动日志，但 `LogActivity::loadLogFile()` 的 ifstream 读到0字节（当前正在写入的 last-run.log 缓冲/文件系统视图未刷新）。
- **解锁后最终包实测** `build-logs/audit-20261221/run11-visual-log-unlocked/002_log_page.png`：
  Eden 本次 `Log page opened bytes=7073`、`显示 73 行`，有内容但日志正文直接显示 `[0;34m[INFO] [0m...`、
  `[0;32m[DEBUG] [0m...` 等原始 ANSI 颜色控制序列，可读性很差。当前源码该页面未改，问题仍在。
  Eden 有内容/真机0字节的差异说明还有文件缓冲/平台时机差异；真机0字节需按真机日志确认修复。
- 结论：运行日志页面真机大概率「暂无日志内容」，且日志正文应剥离 ANSI；属于确定可见的 P1 质量缺陷。

### P1-5 合并弹幕后 OSD 可读性差；EOF 同时显示「已暂停」

解锁后的真实截图（`run9-visual-cyfz-unlocked/004_player_osd_merged.png`、
`run10-visual-eof-unlocked/005_after_eof.png`）确认：

- OSD 顶部栏为半透明，滚动/顶部弹幕仍绘制在其上方。合并多源后密度更大，标题
  「学生会也有洞！ - 第1集」「播放完毕 · 按 B 返回选集」及
  「弹幕：合并·弹弹play中转+Animeko(6887)」被大量弹幕压住，难以辨认。
  `DanmakuOverlay` 只有底部 `bottomInset` 避让，没有顶部 OSD 区域的裁剪/避让；应增大弹幕顶部安全区或让 OSD 不透明并盖在弹幕上面。
- 合并后 6887 条中大量「签/签到」类弹幕，实际画面弹幕非常密集（`005_player_merged_video.png`），
  120 条同屏上限对观感仍偏多；需要按密度/去重或允许用户调节。简繁混合中多数已为简体，仍有少量
  非逐字表可转的用词/日文原文属于源数据。
- EOF 画面底部时间 `23:40 / 23:40` 正确，但左下同时显示 `▶|| 已暂停`，与顶部「播放完毕」语义冲突
  （keep-open 把 eof 映射成了 paused 状态）；建议 EOF 状态单独显示「已结束」而不是可继续播放的暂停图标。

### P1/P2 既有信息架构缺口（本轮未重做全量 UI 截图，源码/前轮实测未变）

- 解锁后真实搜索复测 `run12-visual-search-unlocked/000_search_start.png`：搜索「葬送的芙莉莲」结果**优先展示**，首屏 5 张真实封面/评分完整可见，筛选摘要「未设置（结果优先展示）」，11 行筛选入口在结果下方——此前「筛选挤占首屏」的旧问题已不存在。仍无 Kazumi 的筛选 BottomSheet（属于未做的交互增强，而非阻断问题）。
- 列表加载/错误/空态仍主要是文本状态行，无骨架屏/错误卡片/空态插画；详情页头卡下方虽已前置选集，但评论只读、角色/相关条目不可点，无「信息页 Tab / 线路 BottomSheet / 50·100 分集滚动条」。
- 播放器仍缺可视化选集/线路/弹幕设置/字幕音轨/清晰度面板，依赖快捷键与外部设置页；无真机触摸手势完整验收。
- 主题无动态取色/OLED 真机验证仍不足；真机触摸进度条44px热区、跳过片头片尾OSD、媒体播放状态/防降亮度未真机验收。
- 部分图片（api.bgm.tv 图像302）会落入多个镜像串行回退，真实日志见30s级耗时/SSL握手失败重试；封面加载慢、并发低仍可优化。
- 无照片/视觉截图本轮受锁屏限制；上述既有 UI 项引用先前留存截图与源码，后续应在解锁后用真实番剧重跑视觉验收。

## 三、建议修复顺序（下一步）

1. **P0 播放可用性**：自动选源接入可播放性反馈（mpv 失败自动 next candidate / 记住可用源）；至少保证《学生会也有洞！》默认自动路径能播。
2. **P0 DM84**：标记为动态播放页源，候选规划中不再把其3条线路各重试10s；修复后点击第5集应较快回退到可播源的第5集。
3. **P1 弹幕并发首包**：并行加载/增量合并/缓存，将首包从10–12s降到可接受；解锁后截图检查长源名OSD。
4. **P1 可取消取流与退出**：切页/退出立即取消 PlayResolve，避免后台残留与退出拖延。
5. **P1 日志页**：运行中读日志需 flush/读取自身日志文件可靠路径、剥离 ANSI；修复页面显示。
6. 其余 P2 UI 重构按 gap 清单继续，以真实番剧截图+日志双证据验收。

## 四、持续规则

- 以后的功能/回归验收**必须使用真实番剧 + 真实网络**（如《学生会也有洞！》subject-554779）；
  fixtures 只作为离线确定性辅助回归，不得单独作为验收结论。
- 若桌面锁屏，可用 `--replay` 的真实网络 LiveAudit harness（`tests/live_audit.cpp`）做非交互真实测试，但仍需解锁后补视觉截图和真机确认。

## 五、解锁后的最终包视觉复测（10:36–10:43）

桌面解锁后用真实 release 包（非 replay）通过 Eden GUI 重新截图：

- `run9-visual-cyfz-unlocked/000_start.png`：真实热门 20 部，封面上屏（首部《学生会也有洞！》真实封面）。
- `001_detail_cyfz.png` / `002_detail_episode1_focus.png`：真实详情，状态「已按偏好选择：cyfz · 真实匹配 · 共3条线路」，第1集焦点。
- `003_player_initial.png`：刚进入播放器时真实出现 `弹幕：无(0)` + `00:00/00:00`、白屏（加载中，约十余秒后才出弹幕），没有 loading 文案/转圈；首帧到首条弹幕期间用户可能误以为卡死。
- `004_player_osd_merged.png`：真实视频 + 合并弹幕6887条；OSD 中 `弹幕：合并·弹弹play中转+Animeko(6887)` 能显示但被弹幕覆盖严重（见 P1-5）。
- `005_player_merged_video.png`：OSD 隐藏后的真实播放画面，大量简体弹幕叠加，真实动画帧正常。
- `run10-visual-eof-unlocked/002_near_end_playing.png`：从1392s续播最初几秒为白屏；`004_eof_or_playing_osd.png` 可见片尾ED画面，`005_after_eof.png` 到 `23:40 / 23:40`、顶部「播放完毕 · 按 B 返回选集」、应用未闪退；`006_detail_after_eof_exit.png` 按 B/B 返回详情，状态「已按偏好选择：cyfz」、进度落盘0并保持焦点第1集，进程 Responding=True。
- `run11-visual-log-unlocked/002_log_page.png`：日志页73行有内容但 ANSI 转义码原样可见（见 P1-4）。
- `run12-visual-search-unlocked/000_search_start.png`：真实搜索结果首屏正常（见上文修正）。

视觉复测新增确认的遗留问题：合并弹幕覆盖 OSD（P1-5）、EOF「已暂停」文案冲突、播放器初始加载无 loading 状态；
同时修正了旧报告对搜索首屏的误判。DM84 的 UI 截图/焦点顺序见前轮 `run4` 日志与 `p0-live/run4...` 升序列表截图。
