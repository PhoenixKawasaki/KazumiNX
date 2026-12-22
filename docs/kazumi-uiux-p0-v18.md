# Kazumi UI/UX P0 落地 v18：弹幕字号三档

目标：在弹幕透明度/速度后补齐字号设置，验证 Overlay 实际字号与行高、轨道数与 OSD 状态。

## 实现

- `core/player_math.hpp` 新增 `danmakuFontScaleForIndex(index)`：循环 `1.0x → 1.25x → 0.8x → 1.0x`；主机单测。
- `DanmakuOverlay`：
  - 新增线程安全 `setFontScale(float)` / `fontScale()`；≤0 忽略；
  - `draw()` 使用 `fontSize = 26 * fontScale_`、`lineHeight = 34 * fontScale_`；
  - 可用轨道数按缩放后的行高计算，最多仍 12；绘制 y 坐标/固定弹幕底部位置按缩放行高排版。
  - 与透明度、速度、enabled、OSD 底部裁切/0.55 淡化独立叠加。
- `PlayerActivity`：
  - **Back（− 键）** 注册 `Danmaku font` 动作，循环三档并调用 `videoView_->danmaku().setFontScale`；
  - OSD 1.5 秒提示 `Danmaku font: 125%` / `80%` / `100%`；
  - 日志 `Danmaku font 1.25` / `0.80` / `1.00`；
  - 与 LT 透明度、RT 静音、Start 速度、方向键音量、L3 倍速、R3 调试共存。
- Eden 回放真实播放器流程扩展：
  - 音量/静音/透明度/速度后，Back×3 验证字号 1.25/0.80/1.00；
  - `[Replay] PASS danmaku font -> 1.25 / 0.80 / 1.00`；
  - 再 B×2 退出播放器并继续全部旧回归。

## 验证

- 主机单测通过：字号序列 1.0/1.25/0.8/1.0 断言及既有全部核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256
  `1AA37D5B2BAAD5F0959F9690FC5D20D59FBB984321B66A0A4487ED58B26C86C6`.
- Eden fixtures：`build-logs/v0.4/02/20261220-064359-503/`
  - `Danmaku font 1.25 / 0.80 / 1.00`，`PASS danmaku font -> 1.25 / 0.80 / 1.00`；
  - 原有透明度/速度/音量/静音/播放器退出、详情、选集、热门、搜索筛选全部通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：弹幕显示区域/透明度/字号/速度的持久化、弹幕发送/源切换 UI、亮度、锁定、字幕音轨、清晰度、跳过时间等。真机未验收。
