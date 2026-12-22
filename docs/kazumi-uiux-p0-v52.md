# Kazumi UI/UX v52：交互测试审计 + Material You 布局起步

本轮把自动化测试面扩到最严格 Feature 05 回放，并将主 UI/设置/日志的布局语言向 Google Material You 靠拢；颜色仍全部来自 Switch/Borealis 深/浅主题令牌（不引入 Material 固定色）。

## 测试与发现

- `scripts/build_host.sh`：全部核心主机测试通过。
- `scripts/test_eden.ps1 -Feature 05 -Runs 1 -Covers`：最严格 Feature 级（20 次肩键、主题重建、海报网格、封面错误/竞态、完整用户路径）通过；证据 `build-logs/v0.4/05/20261220-150437-467/`。
- 本轮新增可观察断言：
  - `Material You layout tokens: spacing=4/8/12/16/24/32 shape=24/20/12; colors=Switch`
  - 主机 token 单测：4/8/12/16/24/32 4dp 网格、shape 层级、typography token、icon UTF-8 等。
- 测试与代码审计仍暴露出下一层不足（未在本轮全修）：
  1. **自动化可证性有限**：离线 fixtures 能验证焦点/ID/日志/状态矩阵，但无法验证真实触摸、真机摇杆重复速率、真实视频/弹幕/评论网络延迟、系统 IME 与字体渲染。
  2. **My 页面滚动仍不归我们控制**：它由 Borealis TabFrame 内部滚动；只把搜索/广播设置/日志的 `ScrollingFrame` 改成 CENTERED，My 页在 720p 长内容下仍可能自然滚动焦点滞后。
  3. **Material You 只覆盖主 UI 助手 + 设置/日志**：detail 头部、calendar、player OSD、评论气泡仍保留旧圆角/间距；没有 elevation/tonal elevation 阴影层。
  4. **颜色**：保留 Switch 主题的 background/text/accent/OLED/自定义强调色；未做 Material 动态取色/seed tonal palette（有意保留 Switch 取色设计）。
  5. **触摸与无障碍**：没有自动化触摸注入、无障碍语义/屏幕阅读器测试；手势、焦点朗读、对比度/字号缩放仍待真机。
  6. **状态/反馈**：已有显式确认 Dialog、日志状态行、skip OSD；还没有通用 Toast/Snackbar、错误卡重试插画、请求去抖。

## Material You 布局起步（保留 Switch 色）

- 新增 `core/ui_material.hpp`：
  - 4dp spacing 网格：`4 / 8 / 12 / 16 / 24 / 32`
  - expressive shape：`shapeExtraLarge28 / shapeLarge24 / shapeMedium16 / shapeSmall12`
  - 统一行/芯片 padding：row 14×20、chip 10×18、chipRadius20
- 应用：
  - `main_activity.cpp`：RowButton padding 14×20、圆角 24、marginBottom 8；Bangumi 列表卡圆角 24/间距对齐网格；Poster 卡 padding 8、圆角 24、封面圆角 12、margin 12/16；Suggestion chip/Icon chip 走 chip token。
  - `PlayerSettingsActivity`：设置行 padding 14×20、圆角 24、margin 8；页面 padding 24/32 对齐 spacing token。
  - `LogActivity`：四个操作行 padding 12×16、圆角 24、margin 8；标题/正文间距对齐 token。
- 颜色未替换：页面背景 `pageBackgroundColor()`、surface/raised/outline、accent 仍取 `theme.hpp` 的 Switch/Borealis 深浅主题令牌以及 OLED 调色板。
- `createContentView` 日志 `Material You layout tokens ... colors=Switch`，回放校验实际加载 token。

## 验证

- 主机单测通过：`ui_material` spacing/shape 断言 + 全部既有核心测试（包括新增 Danmaku orderForMode、logLineCount、kClose、skip、comments 等）。
- Eden 最严格 Feature05：`build-logs/v0.4/05/20261220-150437-467/`
  - `PASS 20 shoulder switches`、`Theme mode 1`、`PASS theme and poster grid`；
  - `Material You layout tokens ...` 多次重建输出；
  - 全量旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,032,061 B，SHA-256
  `FF4226551830B6D1DC6C4272022F29769C8B3C679C9A32496F48FDF8218C2D04`。
- MTP 本次检查未连接，本包尚未部署。

## 后续建议

1. 真机/桌面输入注入补充触摸、IME、摇杆重复率与无障碍测试。
2. 把 Material You token 继续应用到 detail/calendar/player OSD，并按宽度断点做 Sidebar/Rail 自适应。
3. 增加截图基准（diff）与首屏像素/密度审计；补通用 Toast/Snackbar/错误重试插画。
4. 优化请求去抖、搜索任意多选 BottomSheet、真实媒体 skip/字幕/音轨等 P0 剩余。
