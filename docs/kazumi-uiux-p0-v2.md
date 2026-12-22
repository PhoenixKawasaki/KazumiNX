# Kazumi UI/UX P0 落地 v2：热门分类标签

目标：补齐 `docs/kazumi-uiux-gap.md` P0「热门」项里缺失的 Kazumi 分类切换，同时保持原热门列表、自动选源/详情回放和手柄焦点顺序。

## 实现

- `BangumiApi::fetchTrending(limit, tag, offset)` 新增 `tag` / `offset`：
  - 空 tag 仍走原 `/kazumi/v1/popular/subjects?limit=20` → `next.bgm.tv` 兜底，不改变旧请求。
  - 非空 tag 走 `/kazumi/v1/popular/subjects?tag=<URL编码>&limit=20`，且不回退到不支持 tag 的 trending 接口。
- 主页面「热门番组」标题下新增分类 chip（对齐 Kazumi 的 ActionChip 分类）：
  - 采集 Kazumi `defaultAnimeTags`：日常/原创/校园/搞笑/奇幻/百合/恋爱/悬疑/热血/后宫/机战/轻改/偶像/治愈/异世界，加上「热门番组」共 16 项。
  - Switch 720p 掌机只有一行高度可用；采用 **每页 6 个分类 + 「更多 ▸」chip** 的单行分页条。第 3 页只有 4 个分类，末按钮变「回到热门 ↺」，可循环。既保留全部 15 个分类，也不把 5 列海报网格挤出第一屏。
  - chip 使用 18px 圆角 + 同值 `setHighlightCornerRadius`，选中 accent/onAccent，与既有卡片/焦点语言一致，同时支持 A 键与触摸。
  - `refreshTrending()` 选择当前 tag 并带请求代次 `trendingRequestGeneration_`，快速切换时旧响应不覆盖新分类。
  - 加载/失败/空态文案按分类显示；刷新按钮 refresh-trending 仍为默认焦点，原焦点路径不变。
  - 热门列表请求清空旧列表后渲染；`Popular tag '<tag>' loaded N items` 日志可用于验收。
- 离线 fixtures：带 `tag=` 的 `/popular/subjects` 请求返回 `subject-950/951` 两个日常分类样本；标准 fixture 的无 tag 响应和重试序列不变。
- 模拟器回放标准流程后新增 P0 回归：
  1. 从 subject-905 向上/左右找到 `popular-tag-1`（日常），按 A 选择分类；
  2. 等待 fixtures 响应并下移，焦点从 refresh-trending 进入 `subject-950` 分类卡片；
  3. 输出 `[Replay] PASS popular tag filter -> ...subject-950`，`test_eden.ps1` 也断言日志 `Popular tag '日常' loaded 2 items`。
- 测试中发现：分类条最初用 16 chips 多行/8列宽版会把 720p 列表挤出并触发焦点/布局问题；已改为单行分页 7 个 chip（6分类+更多），既解决可见性和宽度，也保持完整分类可达。

## 验证

- 主机单测通过：新增 `fetchTrending(20,"日常",0)` 的 URL、tag URL 编码、无 next 回退断言；原搜索分页/搜索历史/自动选源等全通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,733,053 B，SHA-256
  `1B02AE18FF4D71E6542C3339C6258BB8E182F0874488749221D79502F5464DC9`.
- Eden 离线 fixtures 回放：`build-logs/v0.4/02/20261220-033229-650/`
  - `PASS restored subject-902`、`PASS 20 shoulder switches`、`PASS image acceleration toggle`、`PASS theme and poster grid` 全部继续通过；
  - `Popular tag '日常' loaded 2 items` → `PASS popular tag filter -> subject-950`；
  - `Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署到 Switch。
- 真机触摸分类条与「更多/回到热门」分页 chip 尚未实测；模拟器回放已覆盖日常分类的 A 键选择、网络请求与列表替换/焦点进入。
