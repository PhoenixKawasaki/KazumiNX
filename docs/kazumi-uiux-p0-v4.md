# Kazumi UI/UX P0 落地 v4：详情页制作信息（Infobox）

目标：在 v3 标签展示基础上，用同一个 Bangumi 详情响应显示 Kazumi 风格番剧制作信息，仍不改变规则选源、选集与回放焦点。

## 实现

- `BangumiApi::parseSubjectDetailJson()` 扩展解析 `infobox[]`：
  - `key` 字符串；
  - `value` 支持字符串或字符串数组；空 key/空值忽略；
  - 存入 `SubjectDetailResult::infobox`（`SubjectInfoField{key, values}`）。
- `DetailActivity` 在头部卡下、规则源上方新增 `detail-infobox` 卡片（初始 GONE，不占布局）：
  - 与标签共用 `fetchSubjectDetail()` 响应，不额外发请求；
  - 标题「制作信息」18px secondary；
  - 按优先级取常见字段：导演、原作、脚本、分镜、演出、音乐、人物设定、系列构成、总作画监督、美术监督、色彩设计、作画监督、机械设定、摄影监督、原画、音响监督、动画制作、制作、出品、发行、放送开始、放送星期、话数、其他；
  - 最多 10 行；每行左侧 108px key（secondary）、右侧 value（primary，可 grow 换行），数组值用 ` / ` 连接；
  - 16px 圆角、surface 底 + outline；仅展示、不参与焦点。
  - 成功日志 `Detail infobox subject=X loaded N fields`。
- fixtures 详情响应新增 3 个 infobox：导演=测试监督、动画制作=测试制作、话数=12。
- Eden 回放新增断言 `Detail infobox subject=950 loaded 3 fields` 和 `[Replay] PASS detail infobox`；902/905/950 三个详情路径都实际渲染 infobox。

## 验证

- 主机单测通过：detail JSON 新增 infobox 3 字段、key/value 解析断言。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,737,149 B，SHA-256
  `EF6264ECF8AFCE11306AC05D7AF6454BF336225970DA22103B21E5EE2FDF2B8F`.
- Eden fixtures：`build-logs/v0.4/02/20261220-034006-315/`
  - `Detail infobox subject=902/905/950 loaded 3 fields`；
  - `PASS restored subject-902`、`PASS 20 shoulder switches`、`PASS image acceleration toggle`、`PASS theme and poster grid`、`PASS popular tag filter`、`PASS detail tags` 全部继续通过；
  - `PASS detail infobox`、`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 说明：本项落地的是 Bangumi 番剧 infobox 的制作人员/播出/集数信息；独立「角色列表、相关条目、评论、评分入口」仍需后续通过 characters/related/comments API 与 UI 补齐；未真机验收。
