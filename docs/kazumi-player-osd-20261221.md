# 播放器 OSD：快进/后退反馈、实时加载速率、小N头像进度拖动柄（2026-12-21）

## 1. 本轮范围

用户要求：“快进后退和加载也需要 OSD 支持吧，加载显示当前加载速度。进度条上用小N的头显示方便拖拽”。

本轮只实现播放器 OSD。上一轮仅提出的C1字号/间距、删除强调色计划没有并入，仍待确认实施。

## 2. 实际实现

### 2.1 快进/后退瞬态 OSD

- `PlayerActivity::seekRelativeWithOsd(seconds)`统一接管：
  - LB / RB：**后退10秒 / 快进10秒**
  - 方向键左 / 右：**后退5秒 / 快进5秒**
- 动作时显示屏幕中央深色圆角卡片，主色边框和28号白字：
  - 标题：`快进 +5 秒` / `后退 10 秒`
  - 明细：`00:16 → 00:21`（起点→预期目标）
- 卡片显示约1.5秒后自动消失；OSD隐藏状态按方向键会先恢复正常 OSD。
- 底部时间同时立刻切到目标预览，使用高对比暖黄色（`255,213,79`），例如`00:21 / 00:52 · 正在定位…`，避免深色视频上默认蓝色对比不足。
- 底部进度填充与头像也立即移到目标时间，无需等mpv异步回报旧time-pos。
- 原有播放速度倍率、音量/弹幕提示优先级保持；新增`Player OSD seek ...`日志以便验证。
- 绝对定位（点击进度条或拖动提交）也复用同一中央OSD，标题为`定位到 mm:ss`。

### 2.2 加载/缓冲 OSD +实时速度

`PlayerStats`新增来自mpv的实际属性：

| 字段 | mpv属性 | 用途 |
|---|---|---|
| `cacheSpeed` | `cache-speed` | 当前I/O读取/下载速度，bytes/s（与demuxer-cache-state/raw-input-rate相同） |
| `cacheBufferingState` | `cache-buffering-state` | 0–100%缓冲填充到恢复播放的比例 |
| `pausedForCache` | `paused-for-cache` | 是否因等待缓存而暂停 |
| `seeking` | `seeking` | 拖动/跳转后保持预览直到实际seek完成 |

判定：`playbackStarted_`首次见到`timePos>0.01`后置true；启动未出画面或`pausedForCache=true`即加载态。没有依赖`file-loaded`：本轮mpv 0.36实机日志显示该属性在正常播放时仍为false，已修正，不会把正常播放误报成“正在加载”。

- 加载/缓冲时强制保持OSD显示，不会被5秒自动隐藏。
- 顶部状态行优先显示：
  - 首次启动/尚未测到：`正在加载 · 测速中…`
  - 有速度：`正在加载 · 1.7 MB/s · 已缓冲至 00:52`
  - 播放中卡缓存：`正在缓冲 · 80 KB/s · 缓存 4% · 已缓冲至 00:24`
- 速度格式：≥1 MiB/s显示`MB/s`(1位小数)，≥1KiB/s显示`KB/s`，更小显示`B/s`；0显示`测速中…`，不伪造数值。
- 底部时间行在已知缓存速度时也同样显示`· 80 KB/s`，例如`00:23 / 00:52 · 剩余 00:28 · 80 KB/s`。这不只在卡顿时显示，正常边播边下也可读。
- 日志节流：加载状态进入/退出各一条，加载中每秒至多一条`Player OSD loading speed=...B/s ...`，不随250ms刷新刷屏。

### 2.3 进度条上的小N头像拖动柄

- 从既有`src/resources/icon.jpg`的小绿发角色裁出头部，生成透明圆形RGBA资源：
  `src/resources/player/n_head_handle.png`（128×128，26,718B，含亮色圆边+轻微暗影）。
- CMake把它复制到`romfs:/player/n_head_handle.png`；没有网络图片依赖、没有新增字体。
- `PlayerActivity`进度条新增`brls::Image* progressHandle_`，静止尺寸36logical、拖动中40logical；中心始终跟随`position/duration`，位于当前进度填充末端。
- 命中区域仍是原有整条`barHitBox_`（44logical高）；头像是视觉手柄，不必精准戳中头像。
- 拖动流程：
  1. `UNSURE`（首次按下）记录原触点是否位于进度条内；因为Borealis Pan手势在越过识别阈值后会把`startPosition`改写为当时的点，不能再用它判断按下点。
  2. `START/STAY`只在本地更新`scrubPreviewSec_`、40px放大头像、目标时间暖黄标签和`↔ 拖动定位`；**不发送seek命令**，避免手指移动时几十次刷新画面对网络流造成请求风暴。
  3. `END`时只提交一次`seek absolute target`；头像保持目标位置直到`seeking`结束/超时，显示`正在定位…`和“定位到 mm:ss”中央OSD。
- 进度点数学抽到`core/player_math.hpp`：`playbackFraction(position,duration)`与`progressThumbLeft(...)`，边界和端点可单元测试。
- 保留进度条外横向滑动快退/快进（最多±60秒），也走新的瞬态OSD。

## 3. 验证

### 3.1 自动回归

- Host单测：**100% passed**。新增播放比例/滑块位置边界断言（负时间、超时长、0时长、0%/25%/100%）。
- Fixtures最终：`build-logs/v0.4/11/20261221-224913-398`
  - **77 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**
  - 新增加载状态日志在fixture故意不可达视频上表现正确：`Player OSD load begin`→每秒测速→error结束。
- 说明：标准fixture使用的视频端点故意是`http://127.0.0.1:1/test.mp4`，用于播放器控制状态测试而非真实播放。因此另用本地样本做了真实mpv验证。

### 3.2 真实mpv播放（fixtures-only OSD实验室）

在`main.cpp`的`KAZUMINX_FIXTURES`分支增加测试专用`start_player_lab.txt`：暂停自动replay，直接用真实`PlayerActivity`+mpv播放`/switch/KazumiNX/sintel.mp4`。正式release不含该分支行为。

实测结果：

1. **本地文件启动**：`load begin speed=0B/s`→`load end started=true cache=52.1s speed=923355B/s`，证明能识别加载结束并回报真实速度；正常播放后OSD会自动隐藏。
2. **快进 +5秒**：日志`Player OSD seek direction=forward delta=5s from=23.5 target=28.5`；截图Top OSD、中央`快进 +5 秒`及`00:23 → 00:28`、底部暖黄`正在定位…`、小N头像目标位置均可见。
3. **后退 -10秒**：日志`Player OSD seek direction=back delta=-10s from=37.3 target=27.3`；截图可见`后退 10 秒`、`00:37 → 00:27`和头像即时回到目标。
4. **节流真实HTTP**：本机127.0.0.1临时Range服务器以约80KB/s发送同一视频。mpv实际报告：
   - `Player OSD load begin ... pausedForCache=true ... speed=81744B/s`
   - `Player OSD loading speed=81762B/s cache=20.4s state=8 pausedForCache=true`
   - 后续缓存耗尽时OSD自动进入缓冲并持续刷新；恢复后`load end`。
   - 后台窗口截图清楚显示`正在缓冲 · 80 KB/s · 缓存 4% · 已缓冲至 00:24`，底部同时有`· 80 KB/s`和头像位于当前播放点。
5. 截图由原PowerShell捕获的旧蓝色预览态已淘汰；最终采用暖黄标签的版本。调试时验证过快进、后退、加载速度、暂停/恢复、自动隐藏与再次唤出。

### 3.3 拖动路径的验证边界

- `playbackFraction`/`progressThumbLeft`由host单测覆盖；Borealis真实Pan回调实机验证了能接收拖动事件并触发相对滑动seek。
- 通过CUA的窗口定向拖动没有稳定映射到游戏逻辑坐标：探针记录一次注入`down=(452.7,318.0)`而进度条frame为`(24,619,1232,44)`，因此自动注入未命中条内，不能作为“按住头像拖到目标并松手”的端到端成功证据。该探针同时暴露出原`state.startPosition`在快速拖动后会离开起点的风险，故改为追踪原始`UNSURE`触点。
- **需要在Switch或Eden实际触屏/鼠标上人工确认一次拖住头像→移动→松手。** 本轮不把自动注入当作通过。核心绝对提交/预览代码已编译运行，待交互确认。

## 4. 最终产物

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,393,017** | **`72EF0BDDC8732D8C98774BEC797C00A1A48FB55E9560D9612C92350C29E735A5`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,156,601 | `A15DEB4F51A1FA139068076CEE5E6B98D1DDC812A5DB223C1B2A3393A33FCBF9` |
| `build-switch/KazumiNX-replay.nro` | 38,462,649 | `33CE6C3A3B3EE464E919D531BF3A4FD4879E49CA3FBBF512155BC5326D99A7D9` |

- 正式包较上一版增加26,828B，主要来自26.7KB小N头像资源。
- 已停Eden与临时HTTP服务/测试进程，清marker，恢复AppData备份；旧`944F`备份已移除。
- 检查时MTP未连接，**新包尚未部署Switch**。真机需要确认：触屏拖动命中/流畅度、Switch deko3d下头像PNG纹理显示、加载速度真实网络读数刷新频率。 

## 5. 证据

- `docs/player-osd-20261221/osd_loading_speed.webp`：真实节流加载，含当前80KB/s/缓存百分比/缓冲时间。
- `docs/player-osd-20261221/osd_seek_forward5_amber.webp`：最终暖黄预览态，含快进中央OSD、目标时间和小N头像。
- `docs/player-osd-20261221/n_head_handle.png`：透明头像原件。
- `docs/player-osd-20261221/lab_run.log`：本地样本真实播放记录。
