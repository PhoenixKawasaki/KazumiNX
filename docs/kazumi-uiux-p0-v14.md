# Kazumi UI/UX P0 落地 v14：搜索首播星期筛选

目标：补齐 Bangumi 官方搜索 `filter.air_weekday` 星期筛选，继续沿用既有排序/评分/年份/排名条件与真实手柄路径。

## 实现

- `BangumiApi::searchSubjects(keyword, limit, offset, sort="match", minScore=0.0, year=0, rankMax=0, airWeekday=0)` 增加 `airWeekday`：
  - 1..7 时写 `filter.air_weekday: [N]`（1=周一…7=周日）；
  - 0 不写，旧请求不变；sort/offset/minScore/year/rankMax/请求代次逻辑不变。
- 搜索页排名 RowButton 下新增 `search-weekday` RowButton：
  - 标题「星期：不限 / 周一 / 周二 / 周三 / 周四 / 周五 / 周六 / 周日」；
  - A/触摸八档循环，切换后按当前关键词、排序、评分、年份、排名上限从首页重搜；
  - 无关键词时只更新提示；沿用 RowButton 样式，不抢搜索入口默认焦点。
- 日志：
  - `Search weekday changed to 周一`
  - `Bangumi search '日常' sort=heat ok: 2 items (page got 2) minScore=7.0 year=2026 rankMax=1000 weekday=1`
- Eden 回放路径在排名筛选后继续：`search-rank` A → DOWN → `search-weekday` A → 周一重搜 → `[Replay] PASS search weekday -> 周一`，随后 `MpvCore::shutdown()` 正常退出。

## 验证

- 主机单测通过：`searchSubjects(..., "heat", 7.0, 2026, 1000, 1)` POST body `"air_weekday":[1]` 断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,814,973 B，SHA-256
  `087CA37DD633F1EF1EFB010EF6F5759A968E877EB0FB3D4AD568583E0DF2ACC0`.
- Eden fixtures：`build-logs/v0.4/02/20261220-062257-425/`
  - `Search weekday changed to 周一` → `Bangumi search ... minScore=7.0 year=2026 rankMax=1000 weekday=1` → `PASS search weekday -> 周一`；
  - 原有排序/评分/年份/排名、热门加载更多/回顶、热门分类、详情、选集视图、播放器音量、20 shoulder switches、theme rebuild、restored subject-902 全部继续通过；
  - mpv shutdown done，`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：筛选 BottomSheet 多选（多个标签/星期）、排名下限、类型/NSFW、图片搜索、搜索建议、筛选偏好持久化；播放器亮度/静音/锁定/字幕音轨、设置页等仍待做。真机未验收。
