# Kazumi UI/UX P0 落地 v48：详情评论加载更多

目标：在 v46 只读热门评论后补「加载更多评论」，按 Bangumi comments offset 分页追加，最多展示 4 条，避免一次加载过长导致 720p header 布局回退。

## 实现

- `DetailActivity`：
  - 新增 `commentsItems_` / `commentsTotal_` / `commentsLoading_`；
  - `loadSubjectComments()` 首屏 fetch limit=2 offset=0，保存 items/total；
  - `loadMoreSubjectComments()`：未加载完且非 loading 时 fetch limit=2 offset=当前已加载数，追加 items、更新 total；
  - `renderSubjectComments()`：
    - 标题「评论」+ 最多 4 条 `昵称 · 内容`，font14/line19 左对齐；
    - 若已加载数 < total，添加可聚焦/触摸 `comments-more` chip「加载更多评论」；
    - 若焦点在 commentsBox 内（点击更多时），先移至稳定 `fav-toggle` 再 clearViews 重渲染，避免焦点悬空；
    - 全量加载完隐藏 more chip；空/失败保持隐藏。
  - 日志：
    - 首屏 `Detail comments subject=... loaded 2 items total=4`
    - 更多 `Detail comments more subject=950 offset=2 loaded 4 total=4`
- `tests/fixture_http.cpp` comments fixture：
  - total 改为 4；
  - offset=2 返回样本C/D（rate8/7）；
  - 默认 offset=0 返回样本A/B。
- Eden fixtures 回放：
  - 950 详情首屏 PASS 后，程序滚动聚焦 `comments-more`；
  - A → `Detail comments more subject=950 offset=2 loaded 4 total=4`；
  - `[Replay] PASS detail comments more`；
  - 焦点回 fav-toggle → B 退回列表，后续搜索/设置/播放器全部旧回归继续。
- `test_eden.ps1` 新增 comments more 日志/PASS 断言；首屏 comments total 期望更新为 4。

## 验证

- 主机单测通过：comments API offset=2 URL 断言（limit=2&offset=2）+ 所有旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,027,965 B，SHA-256
  `60700314E2C2E1D7C927E14300804BB854C31126F36A367BA649ADEDB5FD523D`.
- Eden fixtures：`build-logs/v0.4/02/20261220-142211-739/`
  - `Detail comments more subject=950 offset=2 loaded 4 total=4`、`PASS detail comments more`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：评论翻页到 total 以上边界/点赞回复/评分吐槽/发评论；信息页 Tab；其它 P0/P1。真机未验收。
