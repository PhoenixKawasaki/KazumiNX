# Kazumi UI/UX P0 落地 v11：搜索年份筛选

目标：在搜索排序/最低评分基础上补齐年份筛选，使用 Bangumi 官方搜索 `filter.air_date`，保持旧筛选条件与手柄路径。

## 实现

- `BangumiApi::searchSubjects(keyword, limit, offset, sort="match", minScore=0.0, year=0)` 增加 `year`：
  - `year > 0` 时写入 `filter.air_date: [">=YYYY-01-01","<(YYYY+1)-01-01"]`；
  - `year == 0` 不写 air_date，旧请求不变；
  - sort / offset / minScore 与 `searchGeneration_` 均沿用。
- 搜索页 v9 最低评分 RowButton 下新增 `search-year` RowButton：
  - 标题「年份：不限 / 2026 / 2025 / 2024」；
  - A/触摸循环四档，切换后按当前关键词、当前排序、当前评分下限从首页重搜；
  - 无关键词时只更新提示；沿用既有 RowButton/圆角样式，不抢搜索入口默认焦点。
- 日志：
  - `Search year changed to 2026`
  - `Bangumi search '日常' sort=heat ok: 2 items (page got 2) minScore=7.0 year=2026`
- Eden 回放真实手柄路径在 v9 评分筛选后继续：`search-score` A → DOWN → `search-year` A → 2026 重搜 → `[Replay] PASS search year filter -> 2026`。

## 验证

- 主机单测通过：`searchSubjects(..., "heat", 7.0, 2026)` POST body 的 `"air_date":[">=2026-01-01","<2027-01-01"]` 断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256
  `B806BB78B36B3701689358FD641C4F419121AB37C8ED75BA27E2835B904F7EDA`.
- Eden fixtures：`build-logs/v0.4/02/20261220-054513-244/`
  - `Search year changed to 2026` → `Bangumi search '日常' sort=heat ok: 2 items (page got 2) minScore=7.0 year=2026` → `PASS search year filter -> 2026`；
  - 原有搜索排序/评分、热门加载更多/回顶、热门分类、详情 Tags/Infobox/角色/相关条目、选集网格列表切换、20 shoulder switches、theme rebuild、restored subject-902 全通过；
  - `Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：多选筛选 BottomSheet（标签/星期/排名区间）、类型切换、图片搜索、搜索建议、筛选偏好持久化。真机未验收。
