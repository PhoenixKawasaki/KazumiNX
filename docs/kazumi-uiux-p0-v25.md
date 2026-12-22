# Kazumi UI/UX P0 落地 v25：弹幕显示区域设置

目标：补齐弹幕显示区域选项，并纳入播放器偏好与「播放与弹幕设置」页，让区域不只是写死的 0.75 轨道高度。

## 实现

- `core/player_math.hpp`：
  - `danmakuAreaForIndex(index)`：循环 `75% → 50% → 100% → 75%`；
  - `danmakuAreaIndexFromValue(value)` 用于从保存值恢复循环档位；主机单测。
- `PlayerPreferences` 新增 `danmakuArea`（默认 0.75，clamp 0.3–1.0），加入 `store.json.playerPrefs` 保存/读取与主机 roundtrip 断言。
- `DanmakuOverlay`：
  - 新增线程安全 `setAreaRatio(float)` / `areaRatio()`（非法 ≤0 忽略，>1 截到 1）；
  - `draw()` 中可用轨道数由写死 `height * 0.75f / lineHeight` 改为 `height * areaRatio_ / lineHeight`；
  - 仍受最多 12 轨、最多 120 条、底部 OSD scissor、0.55 淡化影响。
- `PlayerActivity`：
  - 进入播放器加载偏好时调用 `dm.setAreaRatio(prefs.danmakuArea)`；
  - `Player prefs` 日志追加 `area=75`；
  - `savePlayerPreferences()` 同时保存 overlay 当前 area。
- `PlayerSettingsActivity`：
  - 顶部摘要追加「区域 75%」；
  - 新增 `ps-area` RowButton「弹幕显示区域：75%」副标题「75% / 50% / 100% 循环」，修改立即保存、标签刷新；
  - 日志 `Player settings area 50 / 100 / 75`。
- Eden fixtures 回放：
  - 设置页在静音开/关后聚焦 `ps-area`，A 循环 50 → 100 → 75 恢复默认；
  - 断言 `PASS player settings area -> 50 / 100 / 75`；
  - `store.json.playerPrefs.danmakuArea == 0.75`；
  - 后续播放器偏好加载、音量/静音/透明度/速度/字号全部继续通过。

## 验证

- 主机单测通过：area helper 序列、`PlayerPreferences.danmakuArea=0.5` 保存→JSON→加载断言；全部既有核心测试通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `248890D6E91D021647F5C02D84D4B4CBEDF1A52043FBCECB884C8E31AC608011`.
- Eden fixtures：`build-logs/v0.4/02/20261220-113422-157/`
  - `Player settings area 50 / 100 / 75` 与三条 PASS；
  - 全部既有设置页 mute、搜索筛选/标签/历史、热门、详情、选集、播放器回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：弹幕发送/搜索/源切换 UI、弹幕字号/速度/透明度/区域的「持久化 UI」已做但发送等未做；亮度/锁定/字幕音轨/清晰度/跳过时间、账号/代理/下载/规则/日志页等未做。真机未验收。
