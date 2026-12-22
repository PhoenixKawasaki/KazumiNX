# Kazumi UI/UX P0 落地 v16：弹幕透明度三档

目标：在播放器控制中补一个常用弹幕设置（透明度），对齐「弹幕设置」体验的一部分，并走真实播放器状态验证。

## 实现

- `core/player_math.hpp` 新增 `danmakuOpacityForIndex(index)`：循环 `100% → 70% → 40% → 100%`，主机单测。
- `DanmakuOverlay`：
  - 新增 `setOpacity(float)` / `opacity()`，线程安全更新；
  - `draw()` 的有效透明度 = `alphaScale * opacity_`，继续与 OSD 显示时的 0.55 淡化相乘。
- `PlayerActivity`：
  - **LT（左扳机）** 注册 `Danmaku opacity` 动作，循环三档并调用 `videoView_->danmaku().setOpacity`；
  - OSD 1.5 秒提示 `Danmaku opacity: 70%` / `40%` / `100%`；
  - 日志 `Danmaku opacity 70` / `40` / `100`；
  - 与 RT 静音、方向键音量、L3 倍速、R3 调试互不冲突。
- Eden 回放真实播放器流程扩展（fixture）：
  - 音量 95/100 → 静音开/关 → LT 三档 70/40/100 → 再 B×2 退出播放器；
  - `[Replay] PASS danmaku opacity -> 70 / 40 / 100`；
  - 原有全部回归继续通过。

## 验证

- 主机单测通过：透明度序列 1.0/0.7/0.4/1.0 断言及既有 volume/mute/layout 测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256
  `748454488B4EB3C214129E54F60635B51605487458B6915CFAB9AF154C077914`.
- Eden fixtures：`build-logs/v0.4/02/20261220-063436-822/`
  - `Danmaku opacity 70/40/100`，`PASS danmaku opacity -> 70/40/100`；
  - `Player mute on/off`、`Player volume 95/100`、`PASS player exit` 继续通过；
  - 原有搜索、热门、详情、选集视图回归全部通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：弹幕字号/速度/区域/搜索发送、弹幕源切换 UI、字幕/音轨、清晰度、锁定、亮度、跳过时间设置等；透明度档位未持久化。真机未验收。
