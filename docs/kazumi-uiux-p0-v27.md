# Kazumi UI/UX P0 落地 v27：播放器亮度设置

目标：补齐播放器亮度选项。当前为「我的 → 播放与弹幕设置」的可持久化 100% / 80% / 60% 画面压暗，而不是真机背光控制；同时也为后续手柄/触摸亮度手势提供单一口径。

## 实现

- `core/player_math.hpp`：
  - `brightnessForIndex(index)`：`100% → 80% → 60% → 100%` 循环；
  - `brightnessIndexFromValue(value)` 反推档位；主机单测。
- `PlayerPreferences` 新增 `brightness`（默认 1.0，加载/保存 clamp 0.2–1.0），写入 `store.json.playerPrefs.brightness`，主机 roundtrip 断言。
- `VideoView`：
  - 新增 `setBrightness(float)` / `brightness()`，clamp 0.2–1.0；
  - `draw()` 在 mpv 渲染帧之后、弹幕之前叠加黑色半透明遮罩：alpha = 1 - brightness（最高 0.8）；
  - 弹幕和 OSD 不在遮罩之后绘制，所以亮度只压暗视频画面，不降低弹幕/控制层可读性。
- `PlayerActivity`：
  - 加载偏好时 `videoView_->setBrightness(prefs.brightness)`；
  - `savePlayerPreferences()` 保存当前 VideoView 亮度（任何播放器设置动作都会带上）；
  - `Player prefs` 日志追加 `brightness=100`。
- `PlayerSettingsActivity`：
  - 顶部摘要追加「亮度 100%」；
  - 新增 `ps-brightness` RowButton「亮度：100%」副标题「100% / 80% / 60% 循环（仅画面，不影响弹幕与 OSD）」；
  - 日志 `Player settings brightness 80 / 60 / 100`。
- Eden fixtures 回放：
  - 设置页在显示区域循环后聚焦 `ps-brightness`（滚动到视口内再聚焦），A×3：80 → 60 → 100 恢复默认；
  - 断言三条 `Player settings brightness` 日志与三条 PASS；
  - `store.json.playerPrefs.brightness == 1.0` 断言；
  - 全部旧回归继续。

## 验证

- 主机单测通过：brightness helper 序列、`PlayerPreferences.brightness=0.8` 保存→JSON→加载断言、全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `1C45819E51946E2D5CBA29FA38E054757388783C818E50DF48B1AF77C6EC7759`.
- Eden fixtures：`build-logs/v0.4/02/20261220-115504-272/`
  - `Player settings brightness 80 / 60 / 100` 与三条 PASS；
  - 既有设置页静音/显示区域、双标签搜索、播放器、详情、选集等全部回归通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：手/触摸亮度手势、真机背光、播放器锁定、字幕/音轨、清晰度、跳过时间、弹幕发送/源切换，以及账号/代理/下载/规则/日志页。真机未验收。
