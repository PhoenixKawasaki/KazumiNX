# Kazumi UI/UX P0 落地 v9：搜索最低评分筛选

目标：在 v7 搜索排序基础上补齐一个常用筛选条件（评分下限），验证 Bangumi 官方搜索 filter.rating 链路，并继续走真实手柄路径。

## 实现

- `BangumiApi::searchSubjects(keyword, limit, offset, sort="match", minScore=0.0)` 增加 `minScore`：
  - `minScore > 0` 时在 POST body 的 `filter.rating` 写入 `[">=7.0"]` / `[">=8.0"]`（`%.1f`）；
  - `minScore == 0` 不写 rating 字段，保持旧请求完全不变；
  - sort、offset 分页逻辑与 `searchGeneration_` 代次防旧响应机制沿用。
- 搜索页 v7 排序 RowButton 下新增 `search-score` RowButton：
  - 标题「最低评分：不限 / 7.0+ / 8.0+」；
  - A 键/触摸循环三档，切换后用当前关键词、当前排序、当前分页从第一页重搜；
  - 无关键词时只显示偏好提示；
  - 沿用现有 RowButton 样式，不改变默认搜索入口焦点。
- 日志：
  - `Search min score changed to 7.0+`
  - `Bangumi search '日常' sort=heat ok: 2 items (page got 2) minScore=7.0`
- Eden 真实手柄路径在 v7 排序验证后延伸：
  - `search-sort` A 排序到 heat → DOWN → `search-score` A → 过滤 7.0+ → 重搜；
  - 最后 `[Replay] PASS search score filter -> 7.0+`。

## 验证

- 主机单测通过：新增 `searchSubjects(..., "heat", 7.0)` 的 POST body `"sort":"heat"` + `"rating":[">=7.0"]` 断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,810,877 B，SHA-256
  `ED389CCC97D0E640D03C51634CAFF1D0DA6B2B46306C0B3411F8FF013FB0C39D`.
- Eden fixtures：`build-logs/v0.4/02/20261220-051812-566/`
  - `Search min score changed to 7.0+` → `Bangumi search '日常' sort=heat ok: 2 items (page got 2) minScore=7.0` → `PASS search score filter -> 7.0+`；
  - 原有热门加载更多/回顶、热门分类、详情 tags/infobox/characters/relations、搜索排序、20 shoulder switches、theme rebuild、restored subject-902 全通过；
  - `Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：筛选面板的多选（标签）、年份区间、排名区间、星期、类型切换；图片搜索、搜索建议、筛选偏好持久化。真机未验收。
