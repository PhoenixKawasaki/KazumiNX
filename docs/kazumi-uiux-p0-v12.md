# Kazumi UI/UX P0 落地 v12：播放器音量控制

目标：在 v1 的进度拖动/倍速基础上补齐播放器音量控制，并用真实 mpv 实例在 Eden 中验证。

## 实现

- `core/player_math.hpp` 新增纯函数 `clampVolumePercent()`（0–100 截断），主机单测覆盖。
- `MpvCore`：
  - `PlayerStats` 新增 `volume`、`muted`（读取 mpv `volume`/`mute`）。
  - 新增 `adjustVolume(delta)`：读取 mpv 当前 volume，clamp 后写回 `volume` property。
- `PlayerActivity`：
  - 手柄 **方向键上** `BUTTON_NAV_UP` → 音量 +5；**方向键下** `BUTTON_NAV_DOWN` → 音量 -5；
  - 每次调整显示顶部 OSD `Volume: 95%`（1.5 秒 notice，不影响标题/弹幕信息常态）；
  - 日志 `Player volume 95` / `Player volume 100`；
  - onContentAvailable 播放后日志 `Player opened subject=902 ep=1`；player root 增加 `player-root` id 供回放确认真正进入播放器。
- 回放夹具：
  - mgnacg 第 1 集页面返回包含 `http://127.0.0.1:1/test.mp4` 的 HTML（能解析出媒体 URL，网络快速失败，不拖住 mpv）；
  - Eden 回放（fixture）在选集视图测试后直接聚焦 `episode-1`，滚动到该集再按 A：
    1. resolver 命中 `PlayResolve ok rule=mgnacg episode="第1话" attempt=1 fallback=no`；
    2. 真正打开 PlayerActivity（focus=player-root）；
    3. DOWN → mpv 音量 100→95，日志 `Player volume 95`；
    4. UP → 回到 100，日志 `Player volume 100`；
    5. 两次 B 退出播放器，滚回详情顶部/聚焦 fav-toggle 后 B 返回推荐，继续原有全部回归。
  - 回放末尾在 App::quit 前显式 `MpvCore::instance().shutdown()`，避免 Eden 上 mpv 渲染/网络线程在进程退出阶段卡住；`test_eden.ps1` 超时放宽到 180s 作为余量。

## 验证

- 主机单测通过：音量 clamp 0/95/100 断言，其余核心测试全通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256 `8674A7DEDD01EB3CE9F47801F5C74FB43E6D0676387DA1A8FB92FBE1E623193C`。
- Eden fixtures：`build-logs/v0.4/02/20261220-061454-584/` 通过：
  - `Player opened subject=902 ep=1`、`Player volume 95`、`Player volume 100`、`PASS player opened / volume down / volume up / player exit`；
  - `mpv shutdown done` 后正常退出；
  - 原有选集网格/列表、热门分类/加载更多/回顶、详情、搜索排序/评分/年份等全部继续通过；
  - `Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：音量/亮度触摸手势、静音键、音量持久化、锁定、字幕/音轨、清晰度、弹幕设置/发送、播放中选集/评论；方向键音量的 footer 文案未加（避免宽度/布局风险），目前靠 `Volume: N%` OSD 反馈。真机未验收。
