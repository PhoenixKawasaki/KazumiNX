# Kazumi UI/UX P0 落地 v6：详情页相关条目

目标：对齐 Kazumi 番剧信息页的相关动画条目列表。数据来自 Bangumi `GET /v0/subjects/{id}/subjects`，当前只做展示（不新增可聚焦卡片），保持原选源/选集回放路径。

## 实现

- `BangumiApi` 新增：
  - `fetchSubjectRelations(id)` → `GET https://api.bgm.tv/v0/subjects/{id}/subjects`
  - `parseSubjectRelationsJson()` 支持顶层数组或 `{data}`；只保留 `type==2`（动画，与上游 selectRelatedAnime 一致），按 id 去重；解析 id/name/name_cn/relation/images(large/common/medium/small/grid)/summary。
  - 新增 `SubjectRelation { relation, BangumiItem item }` 与 `SubjectRelationsResult`。
- `DetailActivity`：
  - `loadSubjectRelations()` 与 tags/infobox/characters 并行请求；失败只写日志，不影响规则选源。
  - 相关条目以紧凑文本块显示在 **头部 metaCol 内**（封面右侧、标题/标签/追番按钮列中），不额外添加根级大卡片，避免 720p 下详情总高度继续膨胀；小标题「相关条目」18px，下面单个 multiline Label 每行 `关系 · 作品名`，15px、最多 9 个，最多 9 行。
  - 成功日志 `Detail relations subject=X loaded N items`。
  - 当前条目为展示态、不参与焦点和点击；后续可再做 related-<id> 可聚焦卡片/跳转详情。另把追番按钮 id 设为 `fav-toggle` 便于测试定位。
- fixtures `/v0/subjects/*/subjects` 返回 2 个动画条目 + 1 个 type1 非动画条目（验证过滤）；fixture 名称使用已验证可渲染的「有效图片 / 日常分类样本A/B」与「日常」，规避 Eden 共享字体对部分缺字文本的渲染卡顿；真实数据仍显示 API 返回标题。
- Eden 回放新增断言 `Detail relations subject=950 loaded 2 items` 与 `[Replay] PASS detail relations`；902/905/950 三个详情路径均渲染。

## 验证

- 主机单测通过：relations URL、type2 过滤、去重、displayName、coverUrl、relation 断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,806,781 B，SHA-256
  `B19ED9617859CB7BC788E5B2BB7A3B4D26BF385A9B5A5C4E590E1311B0887ADA`.
- Eden fixtures：`build-logs/v0.4/02/20261220-042548-517/`
  - `Detail relations subject=902/905/950 loaded 2 items`；
  - `PASS restored subject-902`、`PASS 20 shoulder switches`、`PASS image acceleration toggle`、`PASS theme and poster grid`、`PASS popular tag filter`、`PASS detail tags`、`PASS detail infobox`、`PASS detail characters` 全通过；
  - `PASS detail relations`、`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：相关条目不可点击跳转；独立评论、评分入口仍待后续。真机未验收。
- 经验：详情内容在 720p 已接近布局/字体承受边界；新增信息应尽量合并进已有头部 meta 列，并使用可渲染文本，避免拆成额外 root-level 大卡片导致模拟器渲染卡顿。
