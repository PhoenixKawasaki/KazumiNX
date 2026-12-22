# Kazumi UI/UX P0 落地 v23：搜索标签筛选（单选）

目标：在星期筛选之后补一个常用单选标签条件，使用 Bangumi 官方搜索 `filter.tag`，并纳入已持久化的搜索偏好。

## 实现

- `BangumiApi::searchSubjects(..., airWeekday=0, tag={})` 增加 `tag`：
  - 非空时写 `filter.tag: [tag]`；
  - 空字符串不写该字段，旧请求保持不变；
  - sort/offset/minScore/year/rankMax/weekday/请求代次逻辑继续沿用。
- `LocalStore::SearchPreferences` 新增 `tag`，写入 `store.json.searchPrefs.tag`；加载长度保护（>64 清空）；主机单测更新 roundtrip。
- 搜索页星期 RowButton 下、清空历史 RowButton 前新增 `search-tag` RowButton：
  - 八档循环：**不限 → 日常 → 原创 → 校园 → 搞笑 → 奇幻 → 恋爱 → 科幻**；
  - A/触摸切换，切换后按当前关键词、排序、评分、年份、排名上限、星期从首页重搜；
  - 无关键词时只更新提示；标签选中值随搜索偏好持久化。
- 日志：
  - `Search tag changed to 日常`
  - `Bangumi search '日常' sort=heat ok: 2 items (page got 2) minScore=7.0 year=2026 rankMax=1000 weekday=1 tag=日常`
- 回放路径延伸：
  - `search-weekday` A 周一 → DOWN → `search-tag` A 日常 → 重搜 → PASS；
  - 之后用动态滚动视口把 `search-clear-history` 保持可见再 giveFocus（真实路径可继续 DOWN 滚动），清空历史回归继续；
  - `searchPrefs.tag` 检查 `日常`。

## 验证

- 主机单测通过：新增 tag POST body `"tag":["日常"]` 断言、SearchPreferences tag 保存→JSON→加载断言；原有全部核心测试通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,819,069 B，SHA-256
  `7042F7B4E0FD6D3C946ABA62B85C4DFAB4CD5E4B77CCFAEAE1BE711D548900A0`.
- Eden fixtures：`build-logs/v0.4/02/20261220-111533-455/`
  - `Search tag changed to 日常` → `... weekday=1 tag=日常` → `PASS search tag -> 日常`；
  - `Search history cleared: 1 items`、`PASS search history clear` 继续通过；
  - store.json 的 `searchPrefs.tag=日常`，其余筛选/偏好/播放器回归全部继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接（Switch 不在 MTP 列表），本包尚未部署；此前 v22 包已部署。
- 未完成：多选标签/多选星期 BottomSheet、图片搜索、搜索建议；播放器剩余控制、设置子页、下载等。真机未验收。
