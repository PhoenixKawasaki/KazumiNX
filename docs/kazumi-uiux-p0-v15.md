# Kazumi UI/UX P0 落地 v15：播放器静音切换

目标：在 v12 真实 mpv 音量验证基础上补齐静音切换与 OSD 反馈。

## 实现

- `core/player_math.hpp` 增加 `toggledMute(bool)` 纯函数并主机单测。
- `MpvCore::toggleMute()`：读取 mpv `mute` flag，取反写回 `mute` property；`PlayerStats.muted` 已在 v12 暴露。
- `PlayerActivity`：
  - **RT（右扳机）** 注册 `Mute` 动作：切换 mpv 静音；
  - 顶部 OSD 展示 `Muted | Volume: N%`（1.5 秒），未静音时仍为 `Volume: N%`；
  - 日志 `Player mute on` / `Player mute off`；
  - 与 v12 方向键上下 ±5 音量互不冲突。
- Eden 回放真实 mpv 流程（fixture）扩展：
  - Player open → DOWN 95 → UP 100 → RT（mute on）→ RT（mute off）；
  - `[Replay] PASS player mute on`、`[Replay] PASS player mute off`；
  - 再执行两次 B 退出播放器并返回详情/推荐，继续全部回归；
  - 末尾显式 `MpvCore::shutdown()` 正常退出。

## 验证

- 主机单测通过：`toggledMute(false)==true`、`toggledMute(true)==false`；原有 clampVolume / 全部核心测试继续通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256
  `B3B65D7AE7F0BC6BD40B61B5ABE780393E05C0B5586E1F81402B150D2EDF6484`.
- Eden fixtures：`build-logs/v0.4/02/20261220-062741-577/`
  - `Player volume 95` / `Player volume 100` / `Player mute on` / `Player mute off`；
  - `PASS player volume down/up`、`PASS player mute on/off`、`PASS player exit`；
  - 原有所有回归（选集视图、热门加载更多/回顶、热门分类、详情、搜索排序/评分/年份/排名/星期）继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：亮度、锁定、字幕/音轨、清晰度、弹幕设置/发送、播放中选集/评论；音量/静音持久化尚未做。真机未验收。
