# Kazumi UI/UX P0 落地 v28：搜索排名下限筛选

目标：在 v13 排名上限基础上补排名下限，用 `filter.rank` 区间的两个边界组成可调的 [下限, 上限]，继续沿用已持久化的搜索偏好。

## 实现

- `BangumiApi::searchSubjects(..., rankMin=0)`：
  - `rankMin`/`rankMax` 任一 >0 时写 `filter.rank` 数组；
  - 下限非 0 用 `">=rankMin"`，否则保留旧默认 `">=1"`；
  - 有上限时追加 `"<=rankMax"`；
  - 仅设上限的旧请求 body 保持 `[">=1","<=N"]` 不变。
- `SearchPreferences` 新增 `rankMin`（默认 0），`store.json.searchPrefs.rankMin` 保存/加载；加载 clamp ≥0；主机单测 roundtrip。
- 搜索页排名上限后、星期前新增 `search-rank-min` RowButton：
  - 四档循环：不限 / 100 / 500 / 1000；
  - A/触摸切换后按当前关键词、排序、评分、年份、排名上限、星期、标签等重搜；
  - 状态/标题随选中值刷新；日志 `Search rank min changed to 100`。
- `Search prefs loaded` 日志追加 `rankMin=…`；Bangumi search 成功日志追加 `rankMin=100`。
- Eden fixtures 回放：
  - 排名上限 A→1000 后 DOWN 到 `search-rank-min`；
  - A→100，结果日志 `rankMax=1000 ... rankMin=100`，`PASS search rank min -> 100`；
  - 继续 DOWN 到 `search-weekday`（由于新增行导致页面下移，回放用动态滚动把 `search-tag` 等后续控件移入视口）；
  - `store.json.searchPrefs.rankMin==100` 断言，旧回归继续。

## 验证

- 主机单测通过：`rankMin=100/rankMax=1000` POST body `"rank":[">=100","<=1000"]`、SearchPreferences.rankMin roundtrip、全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `3BFCFF26D0C0F9C3EA0359D62DC7368E35F4C62EB5849B469365C01D293ECF35`.
- Eden fixtures：`build-logs/v0.4/02/20261220-120415-269/`
  - `Search rank min changed to 100`、`rankMin=100`、`PASS search rank min -> 100`；
  - 双标签、清空历史、设置页/亮度、播放器等全部旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：多选星期、类型/NSFW、真正任意多选标签 BottomSheet、图片搜索、搜索建议；播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、账号/代理/下载/规则/日志页等。真机未验收。
