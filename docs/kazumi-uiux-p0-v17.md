# Kazumi UI/UX P0 落地 v17：弹幕速度三档

目标：在弹幕透明度之后补齐弹幕滚动速度设置，用真实 Overlay 参数与播放器状态验证。

## 实现

- `core/player_math.hpp` 新增 `danmakuSpeedForIndex(index)`：循环 `1.0x → 1.3x → 0.7x → 1.0x`；主机单测。
- `DanmakuOverlay`：
  - 新增线程安全 `setSpeedScale(float)` / `speedScale()`；非法 ≤0 忽略；
  - `draw()` 中滚动/固定弹幕持续时间按 `duration = original / speedScale_` 缩放；
  - 与透明度、enabled、OSD 显示去底及 0.55 淡化独立叠加。
- `PlayerActivity`：
  - **Start（+ 键）** 注册 `Danmaku speed` 动作，循环三档并调用 `videoView_->danmaku().setSpeedScale`；
  - OSD 1.5 秒提示 `Danmaku speed: 1.3x` / `0.7x` / `1.0x`；
  - 日志 `Danmaku speed 1.3` / `0.7` / `1.0`；
  - 与 LT 透明度、RT 静音、方向键音量、L3 倍速、R3 调试共存。
- Eden 回放真实播放器流程扩展：
  - 音量 → 静音 → LT 透明度 70/40/100 → Start 速度 1.3/0.7/1.0；
  - `[Replay] PASS danmaku speed -> 1.3 / 0.7 / 1.0`；
  - 再 B×2 退出播放器并继续全部旧回归。

## 验证

- 主机单测通过：弹幕速度序列 1.0/1.3/0.7/1.0 断言及既有全部核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256
  `D62C6D4F12A7DE0DB765F4C6C1AF92B8F9C136B4FAD1BB57678C59DBFFEBDB1F`.
- Eden fixtures：`build-logs/v0.4/02/20261220-063922-916/`
  - `Danmaku speed 1.3 / 0.7 / 1.0`，`PASS danmaku speed -> 1.3 / 0.7 / 1.0`；
  - 原有透明度/音量/静音/播放器退出、详情、选集、热门、搜索筛选全部通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：弹幕字号/显示区域/发送/源切换 UI、亮度、锁定、字幕音轨、清晰度、跳过时间等；速度档未持久化。真机未验收。
