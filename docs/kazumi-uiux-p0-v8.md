# Kazumi UI/UX P0 落地 v8：热门加载更多 + 回到顶部

目标：补齐 P0「热门」的加载更多与返回顶部交互，走手柄可达路径并保持 720p 详情回归；在当前布局/字体承受边界内，不新增会挤占高度的大型底部卡片。

## 实现

- 热门分页状态：
  - 新增 `trendingItems_`（已加载全部条目）、`trendingOffset_`、`trendingHasMore_`、`trendingLoading_`、`trendingScroll_`。
  - `refreshTrending(bool append=false)`：初次/刷新/切分类时重置 offset=0 并请求 `fetchTrending(20, tag, 0)`；加载更多时以 `offset=当前已加载数` 请求下一页，追加去重。
  - 初次成功 70 条 fixture 后 `hasMore=true`（got>=20），`get` 使用 offset=70 拉取第二页 2 条，总 72 条，`hasMore=false`。
  - `appendTrendingItems(oldCount)` 只在列表末尾追加新卡片（含对非 5 整除的尾行续接），不清空/重建旧卡片，避免封面缓存重复加载。
  - 加载更多后延迟到下一帧把滚动条拉到底并 `giveFocus(subject-<firstNewId>)`，解决新行在视口外被 natural-scroll 弹回 ScrollingFrame 的问题。
  - 失败保留原列表并提示重试；旧响应通过 `trendingRequestGeneration_` 丢弃。
- 控制器入口（为保持 720p 内容高度，未增加可见底部按钮；action hint 设为 hidden，避免 footer 换行/字体问题）：
  - **L3（BUTTON_LSB）**：加载更多热门番剧；状态行提示 `· L3 more`（仅 hasMore 时）。
  - **R3（BUTTON_RSB）**：回到顶部并聚焦首张热门卡；记录日志 `Trending back to top`。
  - 完整中文提示/可视 FAB 仍需后续设计（见下「未完成」）；触摸端当前不能直接点按钮加载更多，可继续使用触摸/手柄滚动已有内容。
- 测试夹具：`/popular/subjects...offset=70` 返回 972/973 两条，名称使用已验证可渲染的字形；主机单测新增 `fetchTrending(20,{},70)` URL 含 `limit=20&offset=70` 断言。
- Eden 回放新增步骤（在 20 次肩键切换/主题重建后）：
  1. L3 → 日志 `Trending load more offset=70 got=2 total=72` → 焦点进入 `subject-972` → `PASS trending load more`；
  2. R3 → `Trending back to top` → 焦点回到 `subject-902` → `PASS trending back to top`；
  3. 继续原有热门分类、详情 tags/infobox/characters/relations、搜索排序回归。

## 验证

- 主机单测通过（含 offset URL 断言）。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,810,877 B，SHA-256
  `E2046943D0C2F7055822D76CABC6D1697576412E32D2CDF523C51F483B361463`.
- Eden fixtures：`build-logs/v0.4/02/20261220-051346-646/`
  - `Trending load more offset=70 got=2 total=72`、`PASS trending load more -> ...subject-972`；
  - `Trending back to top`、`PASS trending back to top -> ...subject-902`；
  - 原有 restored subject-902、20 shoulder switches、theme rebuild、热门分类、tags/infobox/characters/relations、search sort 全通过；
  - `Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：可视 FAB / 底部加载按钮、上滑自动加载更多、线性进度条、热门浏览位置记忆；触摸手动加载更多暂不可用。真机未验收。
- 调试经验：新增 footer action 文本即使 ASCII 也可能因提示栏高度影响焦点恢复；使用隐藏 action + 状态行短提示，避免改变布局高度/缺字字体路径。
