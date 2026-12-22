# Kazumi UI/UX P0 落地 v26：搜索双标签组合筛选

目标：在单选标签 v23 的基础上增加第二个标签条件，使用 `filter.tag` 数组实现「同时满足」的组合筛选，作为多选标签 BottomSheet 之前的最小可用多标签。

## 实现

- `BangumiApi::searchSubjects(..., tag={}, tag2={})`：
  - 非空标签按 [tag, tag2] 顺序写入 `filter.tag` 数组；
  - 第二个标签为空或与第一个相同不重复入数组；
  - 多标签请求与原有 sort/offset/minScore/year/rankMax/weekday/请求代次兼容。
- `SearchPreferences` 新增 `tag2`，`store.json.searchPrefs.tag2` 保存/恢复；加载/保存长度保护；主机单测 roundtrip。
- 搜索页 `search-tag` 后、`search-clear-history` 前新增 `search-tag-2` RowButton：
  - 八档循环同标签1：不限 / 日常 / 原创 / 校园 / 搞笑 / 奇幻 / 恋爱 / 科幻；
  - 默认「不限」，与标签1一起按当前关键词、排序、评分、年份、排名、星期重搜；
  - 日志 `Search tag2 changed to 原创`；Bangumi search 结果追加 `tag2=原创`；
  - `Search prefs loaded` 日志追加 `tag2=`。
- Eden fixtures 回放：
  - `search-tag` A 日常后，动态滚动把 `search-tag-2` 移入视口并聚焦；
  - A 两次（日常 → 原创），日志/结果 `tag=日常 tag2=原创` → `PASS search tag2 -> 原创`；
  - 再滚动聚焦 `search-clear-history` 并 A，清空历史回归继续；
  - `store.json.searchPrefs.tag2=原创` 断言。
- `test_eden.ps1` 新增 `Search tag2 changed to 原创`、`tag=日常 tag2=原创`、PASS 与 store tag2 断言。

## 验证

- 主机单测通过：双标签 POST body `"tag":["日常","原创"]` 断言、SearchPreferences tag/tag2 roundtrip、全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `C84E655C71C8B43EC319C69633D2CBF9711E76E249CD958CAAE14906865F461C`.
- Eden fixtures：`build-logs/v0.4/02/20261220-114611-050/`
  - `Search tag2 changed to 原创`、`... weekday=1 tag=日常 tag2=原创`、`PASS search tag2 -> 原创`；
  - 搜索历史清空、设置页/静音/显示区域、播放器全部旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：真正任意多选标签 BottomSheet/Ui 芯片、多选星期/排名下限/类型/NSFW、图片搜索、搜索建议；播放器剩余控制、其它设置页/下载/规则/日志等。真机未验收。
