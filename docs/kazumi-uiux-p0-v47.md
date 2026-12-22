# Kazumi UI/UX P1 落地 v47：Typograhy Token 收口到主/详情页

目标：在 v31 排版 token 起步后，继续把 main_activity、detail_activity 中剩余的硬编码数字字号替换为统一 token；数值保持等值，仅收口样式来源。

## 实现

- `core/ui_typography.hpp` 扩充：
  - `kDisplaySmall = 28`
  - `kHeadlineSmall = 24`
  - `kTitleSmall = 18`
  - `kBodySmall = 13`
  - 既有 `kHeadlineLarge30 / kTitleLarge22 / kTitleMedium19 / kTitleSmall18 / kTitleSmall18 / kBodyLarge16 / kBodyMedium15 / kLabelMedium14 / kLabelSmall12` 保持。
  - 主机单测新增 28/24/18/13 数值断言。
- 批量替换且数值等值：
  - `main_activity.cpp`：22 处硬编码字号改 `setFontSize(typography::k...)`（13/14/15/16/19 等）；
  - `detail_activity.cpp`：22 处改 token；
  - `player_settings_activity.cpp` / `log_activity.cpp` 已走 token，无新增替换；
  - 仍保留图标字号 26（IconLabel）与一个 17px 局部标题不强行套不等值 token。
- 主题/焦点/布局/ID 无改变；`Player settings opened; typography ...` 日志断言继续。
- Eden fixtures 全流程回归通过（detail 评论/角色/tag、设置页、搜索、播放器）。

## 验证

- 主机单测通过：扩展 typography token 数值/层级断言 + 全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,027,965 B，SHA-256
  `60B44E4A73E0EC0D0F38E4DDF02CC2641B4357C4F27225DE2025B910EA668E88`.
- Eden fixtures：`build-logs/v0.4/02/20261220-141603-771/`
  - `Player settings opened; typography headline=30 title=19 body=15 label=14`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：系统字号缩放、其余页面/控件的完整 token 收口（player/detail 局部 17/26 等）、图标字号 token、无障碍；其它 P1；播放器剩余控制、其它设置页、搜索 BottomSheet/图片搜索/建议等。真机未验收。
