# Kazumi UI/UX P0 落地 v29：搜索双星期组合筛选

目标：在单星期筛选基础上增加第二个星期条件，用 `filter.air_weekday` 数组实现最多两天的组合，作为多选星期 BottomSheet 之前的最小可用多星期。

## 实现

- `BangumiApi::searchSubjects(..., airWeekday2=0)`：
  - 与 `airWeekday` 一起写入 `filter.air_weekday` 数组；
  - 有效范围 1..7，空/相同值不重复入数组；
  - 仅单星期的旧请求仍为 `[N]`，其他排序/评分/年份/排名/标签/代次逻辑兼容。
- `SearchPreferences` 新增 `weekday2`（默认 0，clamp 0..7），`store.json.searchPrefs.weekday2` 保存/加载；主机单测 roundtrip。
- 搜索页星期1后新增 `search-weekday-2` RowButton：
  - 与星期1相同的八档循环：不限 / 周一…周日；
  - 与星期1同时满足；默认「不限」；
  - 状态/标题刷新、日志 `Search weekday2 changed to 周二`；
  - Bangumi search 日志与 `Search prefs loaded` 追加 `weekday2=…`。
- Eden fixtures 回放：
  - 星期1选周一后，动态滚动聚焦 `search-weekday-2`；
  - A 两次（周一 → 周二），日志 `weekday=1 ... weekday2=2` → `PASS search weekday2 -> 周二`；
  - 再滚动聚焦 `search-tag`，双标签、排名下限、清空历史/设置页/播放器全部旧回归继续；
  - `store.json.searchPrefs.weekday2==2` 断言。

## 验证

- 主机单测通过：双星期 POST body `"air_weekday":[1,2]` 断言、SearchPreferences weekday2 roundtrip、全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `0CFE22D24185B232F272ED743CB68901C3235330B5B2E0E67DF8DB70BDB3F5C7`.
- Eden fixtures：`build-logs/v0.4/02/20261220-120916-749/`
  - `Search weekday2 changed to 周二`、`weekday2=2`、`PASS search weekday2 -> 周二`；
  - 其余筛选、设置页亮度/区域/静音、播放器与旧回归全部继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：任意多选星期/多选标签 BottomSheet、类型/NSFW、图片搜索、搜索建议；播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换；账号/代理/下载/规则/日志页等。真机未验收。
