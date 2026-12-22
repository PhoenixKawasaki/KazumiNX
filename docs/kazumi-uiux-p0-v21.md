# Kazumi UI/UX P0 落地 v21：清空搜索历史

目标：补齐搜索历史管理入口，让持久化历史可以在 UI 中一键清除，同时不影响收藏与观看历史。

## 实现

- 搜索页五档筛选 RowButton 后、最近搜索标题前新增 `search-clear-history` RowButton：
  - 标题「清空最近搜索」；
  - 副标题说明「删除本地保存的搜索历史（不影响收藏与观看历史）」；
  - A/触摸触发 `LocalStore::clearSearchHistory()`；
  - 立即 `renderSearchHistory()` 刷新为空态；
  - 状态显示「已清空最近搜索记录」；
  - 日志 `Search history cleared: N items`（fixture 路径 N=1「日常」）。
- 历史管理相关 store 方法 `clearSearchHistory` 已有主机单测（此前加入），并写入 `store.json`；确认清除后 `searchHistory` 持久化为空。
- Eden 回放真实手柄路径延伸：`search-weekday` A 选周一后 DOWN → `search-clear-history` A → `Search history cleared: 1 items` → `[Replay] PASS search history clear`。
- `test_eden.ps1` 额外读取 SD `store.json`，断言 `searchHistory` 数组为空；同时继续断言 searchPrefs/playerPrefs。

## 验证

- 主机单测通过：`clearSearchHistory()` 空断言、SearchPreferences/PlayerPreferences 往返全部继续通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,819,069 B，SHA-256
  `69DBF1257867D6494BFC8856440AEE25F7E72A27F352FAFE31D0E535E42335D1`.
- Eden fixtures：`build-logs/v0.4/02/20261220-065859-179/`
  - `Search history cleared: 1 items`、`PASS search history clear`；
  - `store.json.searchHistory` 为空；
  - searchPrefs/playerPrefs 持久化断言继续通过；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：搜索建议/图片搜索/多选筛选 BottomSheet、历史单条删除；播放器亮度/锁定/字幕音轨/清晰度/跳过时间、设置分区、离线下载等。真机未验收。
