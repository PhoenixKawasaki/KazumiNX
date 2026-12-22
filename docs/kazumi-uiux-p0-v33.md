# Kazumi UI/UX P1 落地 v33：强调色预设（主题 seed 色起步）

目标：在 OLED 纯黑之后补一个可持久化的强调色预设选择，推进 P1「用户可选主题 seed 色」；当前是四档预设而非任意取色/动态取色。

## 实现

- `core/ui_theme_tokens.hpp` 新增可主机测试的预设 RGB：
  - 默认（沿用 Borealis accent，返回值 0 表示回退）
  - `kAccentPink = 0xE91E63`
  - `kAccentGreen = 0x2E7D32`
  - `kAccentOrange = 0xEF6C00`
  - `accentPresetRgb(index)` 映射；主机单测断言四档值。
- `view/theme.hpp`：
  - 新增 `accentMode()`（0..3）和 `saveAccentPreference()`；
  - `loadThemePreference()` 读取 `sdmc:/switch/KazumiNX/accent.txt`（'0'..'3'，缺失用默认）；
  - `accentColor()` 在 mode !=0 时返回对应预设；`onAccentColor()` 在自定义强调色上用白色前景保持对比；
  - 默认模式继续走 Borealis `brls/accent` 令牌。
- `MainActivity` 的「我的 → 外观」在 OLED 开关后新增 `accent-toggle` RowButton：
  - 标题「强调色：默认 / 洋红 / 绿色 / 橙色」；
  - A/触摸切换 `accentMode()` → 写 `accent.txt` → 日志 `Accent mode N` → `brls::sync(rebuildForTheme())` 立即重建；
  - 重建后卡片/选中态/强调色使用新预设。
- Eden fixtures 回放：
  - OLED 开关恢复 off 后，程序滚动聚焦 `accent-toggle` 并 A：0→1（洋红），日志 `Accent mode 1`、`PASS accent mode 1`，主题重建；
  - 再程序聚焦 `player-settings` 打开设置页；原有全部设置/搜索/播放器回归继续；
  - 脚本启动清 `accent.txt`，结束后断言值为 `'1'`（回放有意保留洋红模式供持久化验证）。
- `test_eden.ps1` 新增 Accent 日志/PASS 与文件断言。

## 验证

- 主机单测通过：accentPresetRgb(0..3) 断言 + OLED/typography/全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `6E3B6513CA1C02A3517A3A4352791365975C0D5C1F29291CB9F46898FE54B698`.
- Eden fixtures：`build-logs/v0.4/02/20261220-123159-942/`
  - `Accent mode 1`、`PASS accent mode 1`；
  - `accent.txt` 为 `1`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：Material 3 动态取色/任意 seed、全页面 typography/组件/动效/响应式、Material Icons；播放器剩余控制、其它设置页、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
