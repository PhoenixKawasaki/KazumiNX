# Kazumi UI/UX P1 落地 v34：Material Icons 图标接入起步

目标：把本地 bundled Material Icons 字体真正注册到 Borealis，并用统一 IconLabel 替换 RowButton 的 Unicode `›` 字符，开始 P1「图标体系」。

## 实现

- 新增 `core/ui_icons.hpp`：
  - Material Icons 码点：`kChevronRight=0xE5CC`、`kSettings=0xE8B8`、`kPalette=0xE40A`；
  - `icons::utf8(codepoint)` 纯函数编码；主机单测校验 `chevron_right` UTF-8 `EE 97 8C`。
- 新增 `view/icon_label.hpp::IconLabel`：
  - 继承 `brls::Label`，从 `Application::getFont("MaterialIcons")` 取字体；
  - 字体无效时回退 `brls::FONT_REGULAR`，保证仍可渲染；
  - 用 `icons::utf8(codepoint)` 设置文字。
- `main.cpp`：窗口创建后调用 `Application::loadFontFromFile("MaterialIcons", "romfs:/material/MaterialIcons-Regular.ttf")`，日志 `Material Icons font loaded=1`。
- RowButton（`main_activity.cpp::makeRowButton`）与 `PlayerSettingsActivity::makeSettingRow` 的右侧 chevron 从 `brls::Label` + `›` 改为 `IconLabel(icons::kChevronRight)`，字号/颜色/边距保持不变，焦点顺序/ID 不变。
- `test_eden.ps1` 新增 `Material Icons font loaded=1` 断言；Eden fixtures 全流程仍通过。

## 验证

- 主机单测通过：Material Icons 码点 UTF-8 编码断言 + 原有全部核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `B5DDBC2A476A63881DA513B5E81DE1450E5E4ECEDC42D4F5A4C9280A9AC5FB7E`.
- Eden fixtures：`build-logs/v0.4/02/20261220-123718-127/`
  - `Material Icons font loaded=1`；
  - 设置页/搜索双星期双标签/播放器等全部旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：全站图标体系（导航、空态、FAB、播放器、搜索等仍无统一图标），自定义字体样式与无障碍；其它 P1 typography/组件/动效/响应式/动态取色等；播放器剩余控制、其它设置页、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
