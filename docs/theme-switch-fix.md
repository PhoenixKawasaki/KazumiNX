# 主题无法手动更改修复（2026-12-20）

## 现象
「我的」→「切换深浅色主题」点击后只改了两三个控件的文字/背景，整个应用看起来仍完全跟随 Switch 系统主题。

## 根因
`applyThemeMode()` 只调了 `SwitchPlatform::setThemeVariant(variant)`。Borealis 和本项目的 `surfaceColor()/primaryTextColor()/secondaryTextColor()/accentColor()` 都是**创建 View 时把 NVGcolor 值拷进控件**的，Platform 的 variant 改了也不会让已存在的 Label/Box 重新取色。之前回放只断言焦点与“Theme mode”日志，没有校验整页视觉，因此漏掉了“设置已保存、界面不刷新”。

## 修复
`src/pages/main_activity.hpp/.cpp`：
- 新增 `MainActivity::restoreTab_`：重建时保持当前栏目。
- 主题按钮点击：`themeMode` 循环（跟随系统→浅色→深色→跟随系统）、`applyThemeMode()`、`saveThemePreference()` 后，通过 `brls::sync` 调 `rebuildForTheme()`。
- `rebuildForTheme()`：
  1. 记录 `restoreTab_ = activeTab_`（「我的」=4）。
  2. `createContentView()` 用新的主题重新构造整套 TabFrame/侧栏/卡片/文字颜色（`loadThemePreference()` 只启动读取一次，mode 已在内存中）。
  3. 在旧视图树仍存活时把焦点移到新树的 `theme-toggle`；随后 `setContentView(newRoot)` 删除旧树并 `onContentAvailable()`；重置 `restoreTab_`。
  4. 日志 `Theme mode X` → `Theme UI rebuilt mode=X tab=4`。
- 之后切换会立即显示浅色/深色；重启仍从 `theme.txt` 读回所选模式。

## 验证
- 主机单测通过；Switch 发布包交叉编译成功。
- Eden 离线 fixtures 重跑 `build-logs/v0.4/02/20261220-022239-854/` 通过（纹理 0、自动选源 mgnacg）。关键日志：
  ```
  Giving focus to brls::Box (id="theme-toggle")
  Theme mode 0
  Giving focus to brls::Box (id="theme-toggle")
  Theme UI rebuilt mode=0 tab=4
  Giving focus to brls::Box (id="image-accel")
  PASS theme and poster grid
  ```
  第一次尝试（`022212-750`）在第 3 步遇到既有异步回填焦点竞态，未到主题步骤；第二次通过。
- 新包：`build-switch/KazumiNX.nro` 29,728,957 B，SHA-256 `A0CBEE4E95D5C680B2184EF053406955ABEEC88A7A7C7FCA739755ACFB220464`。
- 注：本机 Eden 系统主题为 Light，回放把 mode 2→0 时两者恰好都是浅色；回放证明重建/焦点/稳定性通过。深色切换与真机视觉对比仍需真机复测（如需要，可把 `theme.txt` 置 `1` 重启看深色，再点主题按钮观察变浅/重建是否即时生效）。
