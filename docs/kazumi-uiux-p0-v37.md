# Kazumi UI/UX P1 落地 v37：Material Icons 覆盖详情追番与内容卡

目标：在 v34 RowButton chevron 基础上继续把主内容卡的 `›` 与详情「追番」状态图标从文字符号迁移到 Material Icons，并验证切换。

## 实现

- `core/ui_icons.hpp` 新增 Material Icons 码点：
  - `kStar = 0xE838`
  - `kStarBorder = 0xE83A`
  - 主机单测校验 UTF-8 `EE A0 B8` / `EE A0 BA`。
- `MainActivity::makePosterCard`（内容卡）的 `›` 从 Label 文本替换为 `IconLabel(icons::kChevronRight)`；字号/边距/颜色不变。
- `DetailActivity` 详情的追番按钮 `fav-toggle`：
  - 按钮内部改为横向 `Box`（`ROW` + `CENTER`）；
  - 新增 `favIconLabel_ = IconLabel(star/star_border)`，18px、右 margin 4、`onAccentColor()`；
  - `favLabel_` 文本改为「已追番」/「加入追番」不再含 Unicode 星号；
  - 点击切换时同时更新图标文字与 label，日志 `Detail favorite on/off`；
  - id、焦点、onAccent 背景不变。
- Eden fixtures 回放：
  - 902 详情初始 `fav-toggle` 聚焦后 A → `Detail favorite on`，`PASS detail favorite on`；
  - 再 A → `Detail favorite off`，`PASS detail favorite off`，收藏状态恢复；
  - 随后 R3 选集视图、播放器、设置页、搜索全部旧回归继续。
- `test_eden.ps1` 新增四条详情 favorite 日志/PASS 断言。

## 验证

- 主机单测通过：star/star-border 码点编码 + 全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `E76592FA34170A8ACD92B19C1F85581C77FE7256B3353694F4E4C0C3B75AA86D`.
- Eden fixtures：`build-logs/v0.4/02/20261220-125315-531/`
  - `Detail favorite on/off`、`PASS detail favorite on/off`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：导航/Sidebar/空态/FAB/播放器仍无统一图标，Material Icons Rounded/Outlined 双集、图标 token/无障碍；其它 P1 typography 全页收口/组件/动效/响应式/动态取色；播放器剩余控制、其它设置页、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
