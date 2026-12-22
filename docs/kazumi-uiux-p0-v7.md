# Kazumi UI/UX P0 落地 v7：搜索排序

目标：补齐搜索 P0 的排序子项，对齐 Bangumi 官方搜索的 `sort` 选项（match/heat/rank/score）；保留历史/分页与原有焦点路径。

## 实现

- `BangumiApi::searchSubjects(keyword, limit, offset, sort="match")` 新增 `sort`，写入 POST JSON (`"sort": sort`)，默认值保持兼容；主路径仍走 `EchHttpClient`，HTML fallback 仅适用于第一页无 sort。
- 搜索页搜索入口下新增 `search-sort` RowButton：
  - 标题「排序方式：相关度/热度/排行/评分」；副标题列出四档；
  - A 键/触摸循环切换 `match → heat → rank → score → match`；
  - 切换后立即用当前关键词从第 1 页重新搜索；无关键词时只更新偏好提示；
  - 按钮沿用 Radius 16、accent 提示和原有 ListTile 样式，不抢默认搜索入口焦点。
- `performSearch()`：
  - 传入当前 `kSearchSortIds[searchSortIndex_]`；
  - 新增 `searchGeneration_` 代次校验：排序/关键词快速切换时旧响应不会覆盖新结果；
  - 日志 `Search sort changed to heat` 与 `Bangumi search '日常' sort=heat ok: 2 items (page got 2)` 便于验收；
  - 状态继续显示加载/失败/结果，分页加载更多沿用当前排序。
- 测试夹具：
  - `/v0/search/subjects` 返回 2 条搜索样本（980/981，使用可渲染字形）；
  - `test_eden.ps1` 在 fixtures 运行前写 `start_search.txt=日常` 让搜索页启动时自动有查询结果，运行结束清理该文件；标准回放步骤 0 发现启动在 `tab-2` 时先按 UP 两次回推荐，再走既有路径。

## 验证

- 主机单测通过：新增 `searchSubjects(…,"score")` 的 POST body `"sort":"score"` 断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,810,877 B，SHA-256
  `E7F53E7431E0EF9643D5DAD441C2414926ECACE6AAA44B5B56363CD31F2B2AA4`.
- Eden fixtures：`build-logs/v0.4/02/20261220-043358-521/`
  - 通过真实手柄路径：详情 B 返回推荐 → B 进 sidebar → DOWN DOWN 到 tab-2 → RIGHT 进搜索 → 默认搜索入口 DOWN 到 `search-sort` → A；
  - `Search sort changed to heat` → `Bangumi search '日常' sort=heat ok: 2 items (page got 2)` → `[Replay] PASS search sort -> heat`；
  - 原有 restored subject-902、20 shoulder switches、theme rebuild、热门分类、tags/infobox/characters/relations 全部继续通过；
  - `Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：筛选面板（类型/标签/日期/评分/排名/星期）、图片搜索、搜索建议；排序偏好当前仅在运行期保存（未写 SD 设置）。真机未验收。
