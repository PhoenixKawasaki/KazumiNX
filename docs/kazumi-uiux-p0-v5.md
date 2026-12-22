# Kazumi UI/UX P0 落地 v5：详情页角色与声优

目标：补齐 Kazumi 详情/信息页的角色列表展示；数据从 Bangumi characters API 获取，作为规则选源前的独立信息区，不抢手柄焦点。

## 实现

- `BangumiApi` 新增：
  - `fetchSubjectCharacters(id)` → `GET https://api.bgm.tv/v0/subjects/{id}/characters`
  - `parseSubjectCharactersJson()` 支持顶层数组或 `{data:[...]}`；解析 `id/name/relation/images(grid/medium/small/large 择优)/actors[].name`
  - 新增 `SubjectCharacter` / `SubjectCharactersResult`
- `DetailActivity`：
  - `loadSubjectCharacters()` 与 tags/infobox 请求并行执行，使用同一 `alive_` 生命周期保护，失败只写日志不影响选源；
  - `detail-characters` 卡片位于制作信息之后、规则源之前；初始 GONE 不占布局；
  - 标题「角色与声优」；每行角色卡：左侧 48×64 头像（封面构建开启时 CoverImage + ImageLoader，圆角 8）、中间角色名 16px + `CV: 声优A / 声优B` 13px、右侧关系 13px；
  - 12px 圆角、surfaceRaised 底 + outline；最多 12 个角色，其余 `+N`；纯展示、不参与焦点。
  - 成功日志 `Detail characters subject=X loaded N items`。
- fixtures `/v0/subjects/*/characters` 返回 2 个角色（样本角色A/主角/样本声优A；样本角色B/配角/样本声优B、C）。
- Eden 回放新增断言 `Detail characters subject=950 loaded 2 items` 与 `[Replay] PASS detail characters`；902/905/950 三详情路径均实际渲染。

## 验证

- 主机单测通过：characters URL、顶层数组解析、name/relation/image/actors 断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,802,685 B，SHA-256
  `6490EC1D3CBF95B013F3AD806449413C71798C0846D7494690A1ADF462217278`.
- Eden fixtures：`build-logs/v0.4/02/20261220-034412-937/`
  - `Detail characters subject=902/905/950 loaded 2 items`；
  - 旧回放、热门分类、tags、infobox 全部继续通过；
  - `PASS detail characters`、`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：角色卡点击进入角色详情/评论区、独立相关条目/评论/评分入口仍在详情后续清单；未真机验收。
