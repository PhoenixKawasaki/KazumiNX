# Kazumi UI/UX P1 落地 v32：OLED 纯黑主题开关

目标：在深色主题之外提供 OLED 纯黑背景选项（P1 主题能力），使用可测试的纯 RGB token 并在「我的 → 外观」中可切换、立即重建、持久化。

## 实现

- 新增 `core/ui_theme_tokens.hpp`：
  - `kOledBackground = 0x000000`
  - `kOledSurface = 0x121212`
  - `kOledSurfaceRaised = 0x181818`
  - `kOledSurfaceMuted = 0x0C0C0C`
  - `kOledOutline = 0x3C3C3C`
  - 主机单测断言纯 RGB token；不依赖 NanoVG。
- `view/theme.hpp`：
  - 新增 `oledMode()` 持久化开关与 `oledActive() = darkTheme() && oledMode()`；
  - `rgbToken()` 把 token 转 NVGcolor；
  - `pageBackgroundColor / surfaceColor / surfaceRaisedColor / surfaceMutedColor / outlineColor` 在深色+OLED 时改用纯黑调色板；浅色/普通深色路径保持原值；
  - `theme.txt` 缺失时不再提前 return，确保 `oled.txt` 仍能加载；
  - `loadThemePreference()` 读取 `sdmc:/switch/KazumiNX/oled.txt`（'1' 开），`saveOledPreference()` 写入 '1'/'0'。
- `MainActivity::buildProfileTab`：
  - 「外观」后、图片加速后新增 `oled-toggle` RowButton，标题「OLED 纯黑：开/关」；
  - 副标题说明仅深色生效、立即重建界面；
  - 点击切换 `oledMode()` → `saveOledPreference()` → 日志 `OLED mode on/off` → `brls::sync(rebuildForTheme())`；
  - 主题重建后重新按当前 `oledMode` 构建背景/卡片/边框颜色。
- Eden fixtures 回放：
  - 图片加速三档恢复后 DOWN 到 `oled-toggle`；
  - A 开：日志 `OLED mode on`、`PASS oled mode on`（主题重建，焦点回 theme-toggle）；
  - 程序聚焦 `oled-toggle` 再 A 关：`OLED mode off`、`PASS oled mode restored off`（再次重建）；
  - 再程序聚焦 `player-settings` 打开设置页，原有全部设置/搜索/播放器回归继续；
  - script 启动清 `oled.txt`，结束后断言 `oled.txt == '0'`。

## 验证

- 主机单测通过：OLED RGB token 断言 + typography/settings/layout + 全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `5F20540276A36C0FBDE0FEFD018AD29C63813A5956967A101F194285398E593B`.
- Eden fixtures：`build-logs/v0.4/02/20261220-122650-503/`
  - `OLED mode on` / `OLED mode off`、两条 PASS；
  - `oled.txt` 恢复 `0`；
  - 既有设置页全部动作、search 双星期/双标签等旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：用户自定义 seed 色/动态取色；Material Icons、全页面 typography/组件/动效/响应式；播放器剩余控制、其它设置页、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
