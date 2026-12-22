# Kazumi UI/UX P1 落地 v39：响应式海报网格列数（断点起步）

目标：把热门/搜索/追番三个海报网格从写死 5 列改为按窗口宽度取 3/5/6 列，先落列数断点；Eden 的 1920 宽窗口保持 5 列避免破坏既有回放与布局预算。

## 实现

- `core/ui_layout.hpp` 新增 `posterGridColumns(windowWidth)`：
  - `< 1000` → 3 列
  - `1000..2399` → 5 列
  - `>= 2400` → 6 列
  - 主机单测 800/1280/1920/2560。
- `MainActivity`：
  - `createContentView` 打印 `Responsive poster grid width={} columns={}`（`Application::windowWidth`，0 时按 1280）；
  - 追番 `renderFavorites`、搜索 `renderSearchResults`、热门 `renderTrendingList` 的 `i % 5` 改为 `i % columns`；
  - 热门 `appendTrendingItems` 的 `startIndex % 5`、`(i+1)%5` 改为按 columns，分页追加时能连接未满的最后一行；
  - 1920 宽 Eden 仍得到 5 列，和旧焦点几何一致；2560 宽（如未来模式/缩放）得到 6，<1000 得 3。
- Eden fixtures 回放：
  - 日志 `Responsive poster grid width=1920 columns=5`（多次重建同值）；
  - 原有热门网格/详情/20 肩键/主题/海报焦点回归全部继续；
  - `test_eden.ps1` 新增 `Responsive poster grid width=\d+ columns=(3|5|6)` 断言。

## 验证

- 主机单测通过：`posterGridColumns` 断点断言 + 全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `CD9549F5CFEA7DD42EB076038DEE4DC9273F2F6B4B173BDA051510A7E3F1D167`.
- Eden fixtures：`build-logs/v0.4/02/20261220-131229-344/`
  - `Responsive poster grid width=1920 columns=5`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：Sidebar/NavigationRail 随宽度切换、5/6 列实际运行验证（Eden 固定 1920）、字号/间距缩放、FAB/BottomSheet 自适应；其它 P1；播放器剩余控制、其它设置页、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
