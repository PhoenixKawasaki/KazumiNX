# Kazumi UI/UX P0 落地 v44：热门状态栏可点加载更多

目标：让触摸用户也能手动加载更多热门（此前只有 L3 手柄动作）；复用状态栏，不增加新的底部按钮/高度。

## 实现

- `MainActivity::buildTrendingTab` 的 `trendingStatusLabel_`：
  - 新增 id `trending-status`，`setFocusable(true)`；
  - 注册 A 点击动作：`trendingLoading_ || !trendingHasMore_` 时返回 false；否则日志 `Trending touch load more` 并 `refreshTrending(true)`；
  - 调用 `enableTouchTap(trendingStatusLabel_)`：同一点击动作支持触摸（点击状态栏区域）；
  - 状态栏文本/位置/字体不变，不加底部 RowButton/FAB，不增加页面高度；默认焦点仍为原 `refresh-trending`；从刷新按钮 DOWN 仍是第一张海报。
- L3 的 `scroll->registerAction("Load more", BUTTON_LSB, ...)` 保持原样（隐藏动作）。
- Eden fixtures 回放调整（热门 load more 回归）：
  - 先通过程序聚焦 `trending-status`（同逻辑等效 A/触摸点击）并 A → `Trending touch load more` → `Trending load more offset=70 got=2 total=72` → 焦点 `subject-972`，`PASS trending touch load more`；
  - 把 `refresh-trending` 滚动到顶并聚焦，A 重新拉回初始 70 列表（fixture attempt>=3 仍返回同一列表）；
  - 再用原 LSB 动作 → offset70 got2 total72 → `PASS trending load more -> subject-972`，证明原手柄路径保留；
  - R3 回顶 → 流行分类标签等全部旧回归继续。
- `test_eden.ps1` 新增 `Trending touch load more` 与 PASS 断言；原 `Trending load more offset=70 got=2 total=72` / `PASS trending load more` 仍保留。

## 验证

- 主机单测通过：全部既有核心测试（本项仅 UI 行为，复用既有请求/pagination 逻辑）。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `A5A9F927C2BB27E7230E984A07A0543982CF17FFE9280EE6A4CCF6EC70AD7F0D`.
- Eden fixtures：`build-logs/v0.4/02/20261220-135751-770/`
  - `Trending touch load more`、`PASS trending touch load more -> subject-972`；
  - `Trending load more offset=70 got=2 total=72`、`PASS trending load more -> subject-972` 仍通过；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：可见 FAB/按钮、线性进度条、触底自动加载、浏览位置记忆；其它 P0/P1。真机触摸未验收。
