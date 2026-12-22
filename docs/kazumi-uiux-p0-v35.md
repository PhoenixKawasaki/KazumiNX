# Kazumi UI/UX P0 落地 v35：恢复默认搜索筛选

目标：多条件搜索筛选越来越多后，增加一键恢复默认筛选，保留关键词与搜索历史；同时把先前手工逐项筛选的持久化验证收口到「重置默认值」回归。

## 实现

- 搜索页清空历史 RowButton 后新增 `search-reset-filters` RowButton「恢复默认筛选」：
  - 副标题说明清空排序/评分/年份/排名/星期/标签条件，保留关键词与搜索历史；
  - A/触摸点击：
    - 记录重置前完整条件日志 `Search filters reset: sort=heat minScore=7.0 year=2026 rankMax=1000 rankMin=100 weekday=1 weekday2=2 tag=日常 tag2=原创`；
    - 9 个筛选 index 全部归 0：排序/最低评分/年份/排名上限/排名下限/星期1/星期2/标签1/标签2；
    - 同步刷新所有 RowButton 标题（如 `排序方式：相关度`、`年份：不限`、`标签2：不限`）；
    - `saveSearchPreferences()` 写回默认 `store.json.searchPrefs`；
    - 有关键词则重新按默认条件搜索；
    - 日志 `Search filters reset to defaults`。
  - 不清除搜索关键词，不清空历史（清空仍由独立 `search-clear-history` 完成）。
- 主机单测扩展：`saveSearchPreferences(SearchPreferences{})` 后断言 sort=match、tag/tag2 空、minScore0、year/rankMax/rankMin/weekday/weekday2 全 0。
- Eden fixtures 回放：
  - 双标签选完后动态滚动聚焦 `search-reset-filters`；
  - A：日志重置前旧值 + defaults，等待重搜；
  - `[Replay] PASS search filters reset`；
  - 再滚动聚焦 `search-clear-history` 并 A，历史清空回归继续；
  - 结束时 `store.json.searchPrefs` 断言默认值（此前重置前旧值由日志验证）；
  - 先前 `Search ... rankMin=100 ... weekday2=2 tag=日常 tag2=原创` 等筛选结果断言继续通过。

## 验证

- 主机单测通过：SearchPreferences 默认重置断言 + 全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `21587399CD7004A1202D2E1E82CFA44720DB73287FB8CA7B500F3B3FB498DDBB`.
- Eden fixtures：`build-logs/v0.4/02/20261220-124236-529/`
  - `Search filters reset: sort=heat ... tag=日常 tag2=原创`；
  - `Search filters reset to defaults`、`PASS search filters reset`；
  - `store.json.searchPrefs` 为默认值，`searchHistory` 清空；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：筛选 BottomSheet（任意多选标签/多选星期/类型/NSFW）、图片搜索、搜索建议；播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、其它设置页等。真机未验收。
