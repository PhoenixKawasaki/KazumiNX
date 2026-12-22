# Kazumi UI/UX P0 落地 v46：详情热门评论展示

目标：详情页在标签/制作信息/角色/相关条目之后补「评论」只读展示，数据来自 Bangumi next API；不改 header 的 root-level 布局，放在 metaCol 内 compact 区块避免 720p 焦点/布局回退。

## 实现

- `BangumiApi` 新增：
  - `fetchSubjectComments(subjectId, limit=3, offset=0)`：GET `https://next.bgm.tv/p1/subjects/{id}/comments?limit=3&offset=0`，带 Accept/User-Agent；
  - `parseSubjectCommentsJson`：解析 `{total,list}` 或 `data`，字段 user.nickname/username、comment/content、rate、id；纯函数主机可测；
  - 错误路径返回 `subject comments: ...` 错误，不阻塞其它详情加载。
- `DetailActivity`：
  - 新增 `commentsBox_`（`detail-comments`），与 relations 同样的透明紧凑样式，放在 `metaCol` 内、相关条目之后；
  - 新增 `loadSubjectComments()`，在 `onContentAvailable` 与 detail/characters/relations 并行发起；
  - 最多展示 2 条评论：`昵称 · 内容`，font14/lineHeight19 左对齐，空/失败自动隐藏；
  - 完成后日志 `Detail comments subject={} loaded {} items total={}`；
  - 不改 `detail-relations`/`detail-characters` 等 ID 或焦点行为。
- `tests/fixture_http.cpp`：新增 next.bgm.tv subjects comments fixture（total=2，样本A/B，两条「日常分类样本A/B」评论文本，rate8/7）。
- Eden fixtures 回放：
  - 902/905/950 详情都触发评论加载；
  - `Detail comments subject=950 loaded 2 items total=2`、`[Replay] PASS detail comments`；
  - 全部旧回归继续。

## 验证

- 主机单测通过：新增 comments mock fetch 断言 total=2/items/user/content/rate/URL，原有 detail/characters/relations 等全部通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,027,965 B，SHA-256
  `50BC7E55A1C76BCCB0AA294FC2603AA90D1A0696C20927BC6D28A220AA2718E1`.
- Eden fixtures：`build-logs/v0.4/02/20261220-141037-230/`
  - `Detail comments subject=902 loaded 2 items total=2`、`905`、`950`；
  - `PASS detail comments`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：评论分页/更多按钮/评分吐槽/发评论、评论回复/点赞、信息页 Tab 结构；其它 P0/P1。真机未验收。
