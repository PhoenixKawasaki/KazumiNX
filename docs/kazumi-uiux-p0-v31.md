# Kazumi UI/UX P1 落地 v31：Material 3 风格排版 Token 起步

目标：把页面内临时硬编码字号收口成统一 token，迈向 P1「排版」对齐；本轮采用与现有视觉等值的数值，避免回归。

## 实现

- 新增 `core/ui_typography.hpp`，在 `kazumi::typography` 命名空间提供：
  - `kHeadlineLarge = 30`
  - `kTitleLarge = 22`
  - `kTitleMedium = 19`
  - `kBodyLarge = 16`
  - `kBodyMedium = 15`
  - `kLabelMedium = 14`
  - `kLabelSmall = 12`
- 主机单测新增 token 数值与层级顺序断言。
- 现有视觉不变的前提下替换：
  - `main_activity.cpp`：页面 eyebrow → `kLabelMedium`、页面主标题 → `kHeadlineLarge`、设置分组标题 → `kBodyLarge`、RowButton 标题 → `kTitleMedium`、RowButton 副标题 → `kLabelMedium`；
  - `PlayerSettingsActivity`：标题 → `kHeadlineLarge`、摘要 → `kBodyMedium`、设置行标题 → `kTitleMedium`、副标题 → `kLabelMedium`。
- 日志 `Player settings opened; typography headline=30 title=19 body=15 label=14` 供 Eden 回放断言 token 实际接入设置页。

## 验证

- 主机单测通过：token 常数/层级断言 + 全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `5EFA9B67417D646A48E0DDACABD896CA0D537242D07B6ACEA8118725542B58C8`.
- Eden fixtures：`build-logs/v0.4/02/20261220-122139-047/`
  - `Player settings opened; typography headline=30 title=19 body=15 label=14`；
  - 设置页/亮度/区域/恢复默认、双星期/双标签/排名下限、播放器等全部旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：系统字号缩放、全页面 token 收口（详情/日历/播放器仍有大量硬编码）、Material Icons 图标体系、通用组件库/动效/响应式/自定义 seed 色/OLED。真机未验收。
