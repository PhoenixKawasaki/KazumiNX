# Kazumi UI/UX P0 落地 v13：搜索排名上限筛选

目标：在排序、评分、年份筛选之后补齐 Bangumi 排名区间筛选（只设上限），继续沿用官方搜索 filter.rank 与真实手柄路径。

## 实现

- `BangumiApi::searchSubjects(keyword, limit, offset, sort="match", minScore=0.0, year=0, rankMax=0)` 增加 `rankMax`：
  - `rankMax > 0` 写入 `filter.rank: [">=1","<=N"]`；
  - `rankMax == 0` 不写 rank；sort / offset / minScore / year / 请求代次逻辑不变。
- 搜索页年份 RowButton 下新增 `search-rank` RowButton：
  - 标题「排名：不限 / 1000 / 500 / 100」；
  - A/触摸循环四档，切换后按当前关键词、排序、评分、年份从首页重搜；
  - 无关键词时只更新提示；沿用现有 RowButton/圆角样式，不抢搜索入口默认焦点。
- 日志：
  - `Search rank max changed to 1000`
  - `Bangumi search '日常' sort=heat ok: 2 items (page got 2) minScore=7.0 year=2026 rankMax=1000`
- Eden 回放真实手柄路径在 v11 年份筛选后继续：`search-year` A → DOWN → `search-rank` A → 排名上限 1000 重搜 → `[Replay] PASS search rank max -> 1000`，随后 mpv shutdown 正常退出。

## 验证

- 主机单测通过：`searchSubjects(..., "heat", 7.0, 2026, 1000)` POST body `"rank":[">=1","<=1000"]` 断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256
  `84F8307D988DAC6C659362922B432D9F02F67C4C5BDD77326DC8942D26D1E127`.
- Eden fixtures：`build-logs/v0.4/02/20261220-061814-157/`
  - `Search rank max changed to 1000` → `Bangumi search '日常' sort=heat ... minScore=7.0 year=2026 rankMax=1000` → `PASS search rank max -> 1000`；
  - 原有搜索排序/评分/年份、热门加载更多/回顶、热门分类、详情 Tags/Infobox/角色/相关条目、选集网格/列表、播放器音量、20 shoulder switches、theme rebuild、restored subject-902 全通过；
  - mpv shutdown done，`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：多选筛选 BottomSheet（标签/星期/排名下限/类型区间）、图片搜索、搜索建议、筛选偏好持久化；播放器亮度/锁定/字幕等与设置页仍待做。真机未验收。
