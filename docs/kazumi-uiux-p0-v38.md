# Kazumi UI/UX P0 落地 v38：搜索历史单条删除

目标：搜索历史除了批量清空，还可逐条删除；每条历史 chip 后附独立删除 chip，不加长现有历史 word 点击区域。

## 实现

- `LocalStore::removeSearchHistory(keyword)`：
  - 精确匹配并 erase 对应历史项；
  - 变更才 `save()`，不影响其它项/收藏/观看历史；
  - 主机单测：2 条历史中删除「迷宫饭」后剩「芙莉莲」。
- `MainActivity::renderSearchHistory`：
  - 历史排布从每行 4 个 word chip 改为每行 2 组（word + 删除，避免一行 8 chip 溢出）；
  - 每组为 `history-word-i`（原词，点击搜索）+ `history-delete-i`（`×` chip，独立聚焦/触摸）；
  - 删除触发 `removeSearchHistory(word)` → `renderSearchHistory()` 重新渲染；
  - 删除当前聚焦 chip 前先从当前 focus 找 root 并记录稳定 fallback `search-clear-history`；重渲染后 `giveFocus(fallback)` 避免焦点悬空；
  - 日志 `Search history removed: 日常`；状态 Label 提示「已删除该条搜索历史」。
- Eden fixtures 回放：
  - 重置搜索筛选后，动态滚动聚焦 `history-delete-0` 并 A；
  - 日志 `Search history removed: 日常`；焦点稳定回到 `search-clear-history`；
  - `PASS search history single delete`；
  - 再由 `search-clear-history` A 清空（此时 0 条）：日志 `Search history cleared: 0 items`、`PASS search history clear`；
  - `store.json.searchHistory` 为空断言继续。

## 验证

- 主机单测通过：LocalStore 单条删除断言 + 全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `13878D63EA0CA601D29006F8214D2767DC48413AE1B2DB89F5022DE4E7B2EC22`.
- Eden fixtures：`build-logs/v0.4/02/20261220-130258-857/`
  - `Search history removed: 日常`、`PASS search history single delete`；
  - `Search history cleared: 0 items`、`PASS search history clear`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：历史搜索建议/筛选 BottomSheet 任意多选；播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、其它设置页等。真机未验收。
