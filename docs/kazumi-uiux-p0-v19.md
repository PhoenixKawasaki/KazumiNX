# Kazumi UI/UX P0 落地 v19：播放器偏好持久化

目标：把 v12~v18 的播放器音量、静音、弹幕透明度/速度/字号设置写入本地 store，并在下次进入播放器时恢复，避免每次重调。

## 实现

- `LocalStore` 新增 `PlayerPreferences`：
  - `volume`（0–100，默认 100）
  - `muted`（默认 false）
  - `danmakuOpacity`（0–1，默认 1.0）
  - `danmakuSpeed`（>0，默认 1.0）
  - `danmakuFontScale`（>0，默认 1.0）
  - `playerPreferences()` / `savePlayerPreferences()`；加载时 clamp 0–100 / 0–1 / 正数校验；
  - `store.json` 新增顶层 `playerPrefs` 对象，旧 store 没有该字段时自动用默认值，不影响已有 favorites/history/searchHistory/preferredRules。
- `MpvCore` 新增 `setVolume(double)`、`setMuted(bool)` 用于应用已保存的偏好。
- `PlayerActivity`：
  - mpv init 后读取 `LocalStore::playerPreferences()`：
    - 应用 volume/muted 到 mpv；
    - 应用 opacity/speed/fontScale 到 `videoView_->danmaku()`；
    - 用 `danmaku*IndexFromValue()` 把保存值换算成当前循环索引；
    - 日志 `Player prefs volume=100 muted=off opacity=100 speed=1.0 font=100`。
  - 音量±、静音、透明度、速度、字号每次变化后调用 `savePlayerPreferences()` 立即落盘。
- `core/player_math.hpp` 新增从保存值反推循环档位的 helpers，保持循环从恢复值继续。
- Eden 回放 fixture：
  - 启动前删除测试用 `store.json` 确保默认值；
  - 走完音量/静音/透明度/速度/字号后，额外按一次 Start 将 **弹幕速度留在 1.3x**；
  - 回放日志 `[Replay] PASS persisted danmaku speed 1.3`；
  - `test_eden.ps1` 读取 SD 的 `store.json`，断言 `playerPrefs.danmakuSpeed≈1.3`（并检查文件存在）。

## 验证

- 主机单测通过：`savePlayerPreferences` → JSON → `loadFromJsonString` 往返断言 volume=95/muted=true/opacity=0.7/speed=1.3/font=1.25；原有全部核心测试通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,819,069 B，SHA-256
  `2FB83C7221DA7ED53C3D9919EF4E26FC51EA7E38FA731346F31A737A04B5DFD0`.
- Eden fixtures：`build-logs/v0.4/02/20261220-064923-651/`
  - `Player prefs volume=100 muted=off opacity=100 speed=1.0 font=100`；
  - 完整播放器控制链 + `PASS persisted danmaku speed 1.3`；
  - `store.json.playerPrefs.danmakuSpeed = 1.2999999523162842`（float roundtrip，脚本误差 0.001 内）；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：搜索筛选偏好持久化、弹幕源/区域/发送、亮度/锁定/字幕/音轨/清晰度/跳过时间、设置页等。真机未验收。
