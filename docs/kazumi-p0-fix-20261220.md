# KazumiNX P0 交互止血修复与真实网络实测（2026-12-20）

承接 v54 后的深度审计，本轮只做 P0 止血；同时用真实网络、真实番剧在 Eden 里走通
「热门 → 详情/选集 → 自动选源 → 播放」并修复实测新发现的问题。

## 已修复

### 「我的」页与主题

- `buildProfileTab()` 改为 `ScrollingFrame`（`CENTERED`），恢复自然高度；实测 720p 下标题/副标题不再重叠，滚动条可见。
- 分组纠正为「外观（主题 / OLED / 强调色）→ 网络与图片 → 播放与弹幕 → 应用」；所有设置行统一走 `makeRowButton`，无副页面的行不带箭头，`关于 KazumiNX` 不再可获得焦点。
- 主题模式从「跟随系统」第一次按 A 就切到相反外观；主题/OLED/强调色重建后恢复原控件焦点，首次布局后再定位，避免在 `getFrame()` 为 0 时把页面滚到 2000px。
- `syncBorealisThemeTokens()` 真正写入 Borealis 浅/深主题令牌：OLED 下页面/侧栏/对话框背景为纯黑，卡片为深灰；强调色预设同步侧栏、chip、按钮和高亮边框（`brls/highlight/color1/color2`），默认档恢复原厂色。实测纯黑背景值 `#000000`、卡片 `#121212` 左右，洋红预设下侧栏选中条与焦点框一致为洋红。

### 详情与选集

- `Label::setLineHeight` 的单位从错误的像素倍数修正为字号倍数：简介/评论 `1.35f`，日志正文 `1.35f`；评论行从约 266px 恢复到正常行距。
- 核心播放入口前置到头卡下方：状态 → 播放线路 → 剧集网格/列表 → 规则源；简介、制作信息、角色、相关条目、热门评论下移。线路/选集 chip 按 3/4/6 列换行，不再溢出。
- `loadSubjectDetails()` 的 `res.summary` 回填简介卡片；`rank == 0` 不再显示「排名 #0」；`discoverRules()` 按规则名去重，`sdmc:` 优先于 `romfs:`。
- 路由/剧集/评论分页重渲染前保存焦点祖先，优先回焦到新控件或安全回退 `fav-toggle`；剧集解析增加 `resolvingEpisode_` 防连点重入。
- 选源失败走 `friendlySourceError()`；点选已有结果的规则立即显示其剧集。
- 修复实测发现：从播放器按 B 返回详情后状态行仍残留「正在解析第01集播放地址…」，现恢复进入播放前的已匹配源状态。

### 播放与弹幕设置 / 播放器

- `savePlayerPreferences()` 改为先读取既有 `PlayerPreferences` 再增量回写，播放中调音量/静音/弹幕不再抹掉设置页保存的 `danmakuSourceMode`、跳过片头片尾等字段。真实实测：先把 `danmakuSourceMode` 设为 2（弹弹play中转），在播放中按 ↓ 把音量 95→90，退出后 `store.json` 仍为 `danmakuSourceMode: 2`。
- 进度条外层新增 44px 高的透明触控热区 `barHitBox_`（视觉条仍 6px），点击/横拖绝对 seek 使用热区坐标；进度条填充色使用当前强调色。
- 跳过片头/片尾触发时调用 `touchOsd()`；OSD 提示统一中文（音量、静音、透明度、字号、速度、跳过），时间格式超过 1 小时显示 `H:MM:SS`；键位提示改为 Switch 的 `ZL/ZR/+/-`。
- 实测发现：`MpvCore` 的 `MPV_EVENT_END_FILE` 错误只写日志，播放器停在 00:00/00:00 的静止画面。新增 `MpvCore::lastError()`（每次 `play()` 清零）；`updateOsd()` 检测到错误后保持 OSD 显示并提示「播放失败：当前线路无法加载视频，请按 B 返回并更换线路或播放源」。
- 播放设置页摘要同步新增弹幕源/跳过片头/片尾项，chevron 统一 Material 图标，页面内边距走 spacing token。

### 运行日志

- `LogActivity` 重写为无异步延迟的同步渲染，删除无保护的 `brls::sync([this]{ scroll_->setContentOffsetY(100000); })`，消除退出后的 Use-After-Free 风险；不再操作后强制滚底，手柄可正常上下翻阅日志。
- 日志正文行距修正为 `1.35f`；4 个操作行 label `setGrow(1.0f)`，chevron/文本对齐一致。
- 保留原有级别过滤、导出、刷新、行数上限与状态行能力；回归日志中 `log page opened / filter warn|error|all / export / refresh / lines -> 240` 全部通过。

### 稳定性（实测/回归中发现）

- `TaskWorker` 从单线程队列扩为 3 线程持久池（主队列优先于背景封面队列），慢网络/自动检索不再堵住时间表、热门或选集取流。
- `third_party/borealis` 的 NanoVG deko3d `DkRenderer::DynamicCmdSize` 从 `0x20000`（128 KiB）提高到 `0x100000`（1 MiB）。P0 紧凑详情页 + 70 张热门卡同时存在的 fixture 回放曾稳定触发 `dk::detail::RaiseError`（`DkRenderer::DrawStroke` 命令内存耗尽导致 guest PANIC）；扩大后严格回放通过。这是对本地 borealis 的第二处必要修改（第一处为 v53 的 ScrollingFrame 部分可见行修复）。

## 验证

- 主机单测：`bash scripts/build_host.sh` 通过（100% tests passed）。
- 离线严格回放：最终源码重建 `KazumiNX-fixtures.nro`（27,726,013 B，SHA-256 `75A80712460502C3D83EA51F7717777FF9B6BB9CF109CA26AEB062CD4BB72C35`），
  `test_eden.ps1 -Package build-switch/KazumiNX-fixtures.nro -Feature 05 -Runs 1 -Covers`
  通过：77 条 `[Replay] PASS`、0 FAIL、mpv shutdown done、纹理错误 0。
  证据：`build-logs/v0.4/05/20261220-225647-869/`（`last-run.log` / `eden.log`）。
  `ui_replay.cpp` 的「我的」页步骤已改为真实方向键走新顺序并逐项断言重建后的焦点：主题 → OLED → 强调色 → 图片加速 → 播放设置 → 日志。`test_eden.ps1` 的 fixtures 启动同时清理 `theme.txt`，避免上一次测试的主题残留影响首次 A 键断言。
- 最终发布包：`build-switch/KazumiNX.nro`，30,032,061 B，
  SHA-256 `D9EEDB1EAF4251A0B3EBE25C71E860E0B918410FB2D91D73710A83D13FE197C2`。
- **真机部署（2026-12-21 07:04）**：MTP 已连接，`scripts/deploy_mtp.ps1` 删除 Switch SD 卡旧 `KazumiNX.nro` 并写入最终包；MTP 读回 30,032,061 B，SHA-256 `D9EEDB1EAF4251A0B3EBE25C71E860E0B918410FB2D91D73710A83D13FE197C2`，与本地 release 完全一致。真机运行效果待用户在 Switch 上复测反馈。

### 真实网络 + 真实番剧（Eden，最终发布包）

证据目录：`build-logs/p0-live/run4-20261220-224749-final-release-live/`

- 热门：`api.kazumi.fyi` 返回 20 条，封面经 ECH `https://lain.bgm.tv/...` 返回真实图片（例如 55,477 的封面 58,341 B）。截图 `001_trending_final.png`。
- 详情：点开真实热门第 1 部《学生会也有洞！》`subject-554779`；`api.bgm.tv` 经 ECH 返回 HTTP 200：详情 10,050 B、角色 134,464 B、相关条目 1,879 B；`next.bgm.tv` 评论 HTTP 200，`Detail comments subject=554779 loaded 2 items total=1328`。截图 `003_detail_final.png`、`042_cyfz_pref_episode_focus.png`。
- 自动选源：同一包不同启动先后自动选中过 Fantuan / blbl / DM84 / cyfz（取决于哪个源先返回精确匹配，偏好源存在时优先）；`friendlySourceError`、线路/剧集数随源正确刷新。
- 真实播放：最终包自动优先选中已记忆的 `cyfz`，`PlayResolve ok rule=cyfz episode="第1集" attempt=1 fallback=no`；`Player opened subject=554779 ep=1`，播放时间推进并保存 `Player progress saved subject-554779 ep=1 pos=36.8`。截图为实机解出的动画画面（`044_live_final_video_pink.png`）及 OSD（`043_live_final_osd_pink.png`：标题《学生会也有洞！ - 第1集》、00:18 / 23:40、弹幕：弹弹play中转(2712)、粉色进度条）。日志：`live-final-run.log`。
- 真实 OSD/交互：播放中按 ↓ 音量 95→90，OSD 显示中文「音量：90%」且 `store.json` 音量落盘；暂停/缓冲时间在后一次实拍推进（`010_live_playing_final.png` 00:02/23:40 缓冲至 00:04；暂停后 00:10/23:40 缓冲至 00:17，`012_live_back_confirm_final.png`）；按两次 B 退出后进度保存、详情状态恢复（`013_live_return_detail_final.png` 来自加入焦点强调色令牌同步前、其余 P0 代码相同的包 D6F6…；最终包 D9EE… 复核见 `live-final-run.log` 的 `Player progress saved ... pos=36.8`、`043`/`044`）。两包之间仅主题 focus 色 token 同步不同。
- 主题真实观感：`020_profile_light_final.png`（浅色滚动正常）、`021_profile_dark_final.png`（一键深色，焦点仍可见）、`023_profile_true_oled_final.png`（纯黑背景）、最终包 `030_start_oled_pink_accent_final.png` / `031_profile_oled_pink_unified_final.png`（OLED+洋红：侧栏选中条、chip、焦点框、进度条统一洋红）；`033_log_page_final.png`（日志正文紧凑、四行等宽、焦点正常）。
- 失败反馈复核：同一最终 release 的首次实测中自动选到 `DM84`，其解析经备用线路（attempt=4 fallback=yes）得到可解析 URL，但 mpv 播放时报 `tls: A fatal alert message ...` / `loading failed`；新 OSD 正确显示中文失败提示（`006_dm84_player.png`），按 B 回详情后不再残留「正在解析…」（`007_return_detail_fixed.png`）。手动改选 `cyfz` 即正常播放。

## 仍未解决 / 未验证边界

- **部分真实播放源与 Switch 内置 mpv/FFmpeg 的 TLS 不兼容**：实测 `svip.dyttplay1.com`（blbl）与 `svip11.czzyplay.com`（Fantuan）的 HTTPS m3u8 在 mpv 中收到 `fatal alert`，而 Windows curl 可正常取到同一 URL（blbl HTTP 200 / 97 B master，Fantuan 302→m3u8 200）；`cyfz` 经 `ossvod` 返回的流可正常播放。自动选源可能先选中不可播源，目前需 B 返回换源；后续应做按源预检/播放失败自动尝试下一候选，而不是降级为 HTTP。
- 触摸进度条 44px 热区、跳过片头/片尾 OSD、真实 Switch 的媒体播放状态/防降亮度仍未用真机触摸与真机系统验证（Eden 的 `appletSetMediaPlaybackState` 返回 0x5f59，已有 `appletReportUserIsActive` keepalive 兜底；主机纯逻辑覆盖跳过判定）。
- P1 的仓库规范、组件库、搜索/详情大 Tab 重构未在本轮实施（用户仅选择 P0）。本轮未新增 git commit。最终包已部署到 Switch SD 卡并经 MTP 读回校验，但真机屏幕/性能/触摸复测仍待用户在 Switch 上确认。
