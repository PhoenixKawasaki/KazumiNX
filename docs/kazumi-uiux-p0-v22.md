# Kazumi UI/UX P0 落地 v22：我的设置分区

目标：按 Kazumi 设置页的 Material 3 分组语言，对现有「我的」页做无行为破坏的分区重排；为后续设置项腾出清晰层级。

## 实现

- `core/ui_layout.hpp` 新增设置分组配置：
  - `settingsSectionCount() == 3`
  - `settingsSectionTitle(0/1/2) = 外观 / 网络与图片 / 应用`
  - 主机单测断言数量与标题，UI 直接复用该配置，避免文案漂移。
- `MainActivity::buildProfileTab`：
  - 页面标题「我的」+ 环境说明之后插入 **外观** 分组标题；
  - 现有主题当前值/主题切换按钮归入「外观」；
  - 主题按钮后、图片加速当前值/图片加速按钮之前插入 **网络与图片**；
  - 关于/退出之前插入 **应用** 分组标题。
  - 分组标题：16px secondary、marginTop 8/marginBottom 6，无焦点、不抢默认焦点，不改 theme-toggle → image-accel 的焦点顺序。
  - 日志 `Settings sections rendered: 外观 / 网络与图片 / 应用` 供回放断言；主题重建时会按新主题颜色重新构建分组标题。
- Eden 回放沿用原路线（进入我的页、切换主题/加速）：继续通过；脚本新增分组日志断言。

## 验证

- 主机单测通过：settingsSectionCount/title 断言 + 全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,819,069 B，SHA-256
  `C1D9081C60B968D87EB470FBE1089048E6593D6D7C18C10FE2A22523AAB33122`.
- Eden fixtures：`build-logs/v0.4/02/20261220-070336-821/`
  - `Settings sections rendered: 外观 / 网络与图片 / 应用`（含主题重建后再次渲染）；
  - `Theme mode 1`、焦点 theme-toggle → image-accel、20 shoulder switches 等全部继续通过；
  - 全部搜索筛选/历史、热门、详情、选集、播放器回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- 2026-12-20 09:53 MTP 连接后已部署到 Switch，读回验证一致：
  - 路径：`sdmc:/switch/KazumiNX.nro`
  - 远端大小：29,819,069 B
  - 读回 SHA-256：`C1D9081C60B968D87EB470FBE1089048E6593D6D7C18C10FE2A22523AAB33122`
  - 读回文件：`build-logs/mtp-verify-p0-v22/KazumiNX.nro`，与本地 release 哈希一致。
- 本次只做分组结构，未新增设置子页：账号/代理/播放器设置/弹幕设置/下载管理/规则商店与编辑/日志页等仍待做。真机未验收。
