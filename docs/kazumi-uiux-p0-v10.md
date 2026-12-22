# Kazumi UI/UX P0 落地 v10：选集网格/列表视图切换

目标：补齐 P0「选集」的网格/列表双视图切换。保留 50 集分页、线路 chip、历史集高亮与自动选源回归。

## 实现

- 新增纯布局 helper `core/ui_layout.hpp::episodeGridColumns(bool listView)`：默认 4 列，listView=true 为 1 列；主机单测锁定。
- `DetailActivity`：
  - 新增 `episodeListView_`（默认 false 网格）。
  - 在详情 `ScrollingFrame` 注册 **R3（BUTTON_RSB）** 动作 `Episode view`（hidden，不占 footer 高度）：切换 grid/list，更新日志 `Episode view mode list/grid`，并把 `statusLabel_` 设为 ASCII 提示 `Episode view: list (R3)` / `Episode view: grid (R3)`。
  - 从 `renderRoad()` 抽出 `renderEpisodes()`：切换视图只 clear/rebuild `episodesBox_`，不重建 roadBar，不重置已选线路；50 集分页范围与历史高亮保持。
  - `episodeGridColumns()` 用于每行数量；list 模式每集独占一行，grid 模式每行 4 个（沿用现有 makeChipButton 样式）。
  - 早前尝试在头部 quickRow 放可见 toggle chip 时，额外控件触发 720p 详情关闭后的焦点/布局卡顿；最终改为 hidden R3 动作，不添加可见视图或 footer 提示，避免改变高度。
- 测试 fixtures/回放：
  - 902 自动选源完成后，按 R3 进入 list 模式（`Episode view mode list`），再按 R3 恢复 grid（`Episode view mode grid`）；
  - 日志 `[Replay] PASS episode list view`、`[Replay] PASS episode grid view restored`，随后 B 返回并继续全部旧回归。
  - `test_eden.ps1` 增加 `Episode view mode list` + `PASS episode list view` 断言。

## 验证

- 主机单测通过：`episodeGridColumns(false)==4`、`episodeGridColumns(true)==1`。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,810,877 B，SHA-256
  `C58514C5B091BBF1E37FF10E6B44905CD2065A54BD2C1D6418433F24D0A933CE`.
- Eden fixtures：`build-logs/v0.4/02/20261220-054057-946/`
  - `Episode view mode list` → `PASS episode list view` → `Episode view mode grid` → `PASS episode grid view restored`；
  - `PASS restored subject-902`、20 shoulder switches、theme rebuild、热门加载更多/回顶、热门分类、详情 tags/infobox/characters/relations、search sort/score filter 全部继续通过；
  - `Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：可见/触摸的视图切换按钮（当前仅 R3）、线路选择底部面板、批量下载、列表模式的更紧凑排版；真机未验收。
