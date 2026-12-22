# Kazumi UI/UX P0 落地 v3：详情页标签

目标：补齐 `docs/kazumi-uiux-gap.md` P0「详情页」里缺失的番剧标签展示，同时保留自动选源、选集与原有回放焦点。

## 实现

- `BangumiApi` 新增：
  - `fetchSubjectDetail(subjectId)` → `GET https://api.bgm.tv/v0/subjects/{id}`，走 `EchHttpClient`（离线/失败 fallback curl）；超时 12s，GET + Accept JSON。
  - `parseSubjectDetailJson()` 解析 `summary` 与 `tags[]`（`name`、`count`），可独立主机单测。
- `DetailActivity`：
  - 头部卡标题元信息下新增 `detail-tags` 容器（加载中隐藏，不占布局/焦点）。
  - `onContentAvailable()` 与自动选源并行请求番剧详情标签；结果回 UI 后按每行 5 个渲染 pill：13px 文字、12px 圆角、surface 底 + outline。
  - 标签仅展示、不抢焦点；最多显示 12 个，剩余显示 `+N`。
  - 失败只写日志 `Detail tags subject=X failed: ...`，不影响原本的选源/选集流程；成功日志 `Detail tags subject=X loaded N items`。
  - 每个详情页（902 有效图片、905 延迟图片、950 分类样本）都会走实际标签请求路径。
- 离线 fixtures：`api.bgm.tv/v0/subjects/<id>` 返回 2 个标签「日常」「原创」与 summary；供 Eden 回放确定性验证。
- Eden 回放新增：热门分类切到日常 → `subject-950` 卡片 → A 进入详情 → 标签请求 → 断言 `Detail tags subject=950 loaded 2 items` 与 `[Replay] PASS detail tags`；之前 902/905 的详情标签加载也保留在日志。

## 验证

- 主机单测通过：新增 `fetchSubjectDetail(950)` URL、summary、tags name/count 解析断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,733,053 B，SHA-256
  `ED505FFF88FC8763C8C195AC7D040FA873AFB850DBCB835E9AB26F0FDB848CAB`.
- Eden fixtures：`build-logs/v0.4/02/20261220-033603-980/`
  - `Detail tags subject=902 loaded 2 items`、`subject=905 loaded 2 items`、`subject=950 loaded 2 items`；
  - `PASS restored subject-902`、`PASS 20 shoulder switches`、`PASS image acceleration toggle`、`PASS theme and poster grid`、`PASS popular tag filter` 继续通过；
  - `PASS detail tags`、`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：标签点击跳搜索、制作人员/角色/相关条目/评论/评分入口仍属详情信息补全的后续项；当前只落地标签展示。真机触摸/视觉未验。
