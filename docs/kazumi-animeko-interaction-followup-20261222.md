# 本机 Kazumi / Animeko 交互探索与 KazumiNX 后续跟进建议（2026-12-22）

## 0. 实际探索范围与限制（先说明证据等级）

- 通过本机 CUA 发现已安装 **Kazumi**（Flutter MSIX `com.flutter.kazumi_wbnnev551gwxy!kazumi`）与 **Animeko**（`C:\Program Files\Animeko\Ani.exe`），开始前均未运行。
- **Animeko** 已实际启动。首次启动约十余秒后窗口出现，桌面版深色 Explore 首页完整显示时尚趋势海报、Continue Watching 空态提示、Recommendations 推荐区；截图见 `docs/kazumi-animeko-interaction-20261222/animeko_explore_desktop_observed.webp`。最初图片未加载，等待后完成加载。
- 尝试通过 CUA 后台鼠标点击 Trending 海报与搜索图标、键盘 Tab、前台激活；当时 Windows 前台为 “Windows Security”授权提示，`activate` 返回 `FOREGROUND_DENIED`；用户确认已处理后复查前台为 Ani，但窗口定向点击仍返回 dispatched、画面没有导航（可能桌面 Compose/Skia 不接受该后台输入），不能用系统输入（本会话 `systemInput:false`）。因此 **Animeko 只直接观察了 Explore 首页，不宣称现场走过详情/选集/播放流程**。
- **Kazumi** 的 CUA 访问请求多次 `APP_ACCESS_TIMED_OUT`，未获授权，未能实际启动或操作，不编造 Kazumi 现场观察。
- 探索后已关闭本次启动的 Animeko 进程；未登录账号、未改设置。以下除“现场观察”外的 Animeko 行为来自本地 `reference/Animeko` 源码，KazumiNX 现状来自当前仓库代码；属于源码级对照，不是本机 UI 全程实录。

## 1. 现场观察到的 Animeko Explore 交互

### 1.1 桌面布局与导航

- 左侧窄导航：Explore（放大镜）、Collection（星标）、Downloads（勾选/下载）、底部 Settings（齿轮）。
- 顶栏：Explore 标题、搜索图标、设置齿轮、Sign In（本次未登录）。
- 内容区：Trending → Continue Watching → Recommendations；内容在垂直页面下面还继续延伸（截图下沿能看到下一排内容）。

### 1.2 Trending

- 不是固定五列网格，而是**水平海报轮播**：可见从右侧进入、左侧移出的多张卡片；卡片底图叠标题。
- 区域右上同时有 **Anime Schedule** 与 **More >**，是两个独立入口，不只是装饰标题。
- 海报图片异步加载；空暗卡随后替换成封面，页面不因个别封面延迟整体阻断。
- 源码 `ExplorationScreen.kt`：点击 Trending 卡片带来源 `home_trending` 进入对应 SubjectDetails；`More` 进入 `TrendingRanking` 排行页；`Anime Schedule` 进入日程页。轮播有 `onClickScroll` 水平翻动状态及首次横向导航提示。

### 1.3 Continue Watching

- 截图现场显示的是**明确空态**：`Continue Watching` 标题下写 `Follow an anime as "Watching" and it will appear here`，而不是放空卡/隐藏标题。
- 源码 `ExplorationScreen.kt` 显示数据来自 `followedSubjectsPager`，卡片有两类动作：
  - 点击封面/卡片 → 进入该条目详情；
  - 点击播放 → 若有 `nextEpisodeIdToPlay`，**直接进入下一应看集**，无需先绕回详情再选集。

### 1.4 Recommendations

- 独立于 Trending 的推荐区，多个海报卡横排；点击带来源 `home_recommendation` 进详情。
- Trending/Recommendations 有独立分页源及加载错误态；不是把所有内容拼成一个静态数组。

## 2. 源码补充：Animeko 关键交互模型（供后续跟进的候选）

### 2.1 搜索：连续输入联想 + 历史移除 + 排序/年份/季度依赖

`app/shared/src/commonMain/kotlin/ui/main/SearchViewModel.kt`：

- 有独立 **suggestionsPager(query)**，随输入取得补全建议；另有搜索历史 pager 和移除某条历史的 `RemoveHistory`。
- `ChangeSort` 保留当前查询只改排序并刷新。
- `ChangeYear` 切换具体年份时保留季度；清到全部年份会连带清除季度。
- `ChangeSeason` 规则：**季度从属年份**——没选年份不能单独选季度；只在 `intent.season==null || query.year!=null` 时接受，UI禁用与状态兜底双保险。
- `Play` 会先取该条目观看记录中下一个应看集，直接导航到 episode；`SelectResult` 进详情并记录来源/位置。

**KazumiNX现状/建议：** 当前已有搜索历史、热门词、排序/完整题材、放送周几/年份正反向范围、评分排名与手动输入，**没有输入中建议**。年份季度关系可借鉴：若以后把年份细化为季度，必须保持“季度依赖年份、清年份也清季度”，不可出现孤立季度。搜索历史当前是删除需确认，Animeko是轻量移除；触屏可保留确认，手柄可评估低摩擦删除。

### 2.2 媒体源选择：自动匹配与手动查找双轨、显示排除原因

`ui-mediaselect/.../AutoMatchPage.kt`、`BtListPresentation.kt`：

- 自动匹配失败并不是死路：`onRequestManualSearch` 提供“找不到想看的？手动查找”。
- 点击选集后先呈现媒体选择/自动匹配进度，用户可切换手动浏览；BT列表有自己的来源/集数/分辨率/字幕等筛选 chips，并有“显示被排除的 N 条”展开，不是默默丢弃。
- 偏好包括可用分辨率、字幕语言、来源；排除原因有 Enum（集数不符、无字幕、平台不支持等）。
- 观看进度与“下一集”驱动 Explore 的继续观看，而不是每个入口都重新选集。

**KazumiNX现状/建议：** 已有自动查询全部规则、匹配评分、首选源记忆、失败多候选回退；新加 Animeko JSON源也进入同一体系。仍缺用户可见的**手动查找入口/线路明细解释/质量元数据筛选（分辨率、字幕、来源）**，自动失败多显示“未搜索到/失败”。下一优先是：候选列表显式列“匹配标题、来源、线路/集数、失败原因”，允许重试或忽略某源，而不是继续增加隐蔽重试。

### 2.3 番剧详情：收藏是可编辑状态；标签是入口；评价与缓存是独立动作

`ui-subject/.../SubjectDetailsPage.kt`：

- 有收藏状态编辑按钮（登录提示/可编辑 collection type）与单独“写评价”按钮；封面可作为图片查看器入口。
- 标签有 `onClickTag` 导航动作；评论链接/图片可点击；外链有警告前缀。
- `onClickCache` 进入该条目的缓存/下载管理；详情不只是静态简介+相关条目。
- 源码中桌面/移动布局不同但动作概念统一：看详情、改追番状态、写评价、进缓存。

**KazumiNX现状/建议：** 当前有追番开关、简介、标签（尚未作为筛选入口）、角色/staff只读、可点击相关条目、评论分页；尚无多状态收藏（在看/想看/看过/搁置/抛弃）、写评分/评价、缓存详情。最值得先补的是收藏五态和详情标签→用该tag搜索，而非继续加只读字段。

### 2.4 日程

`ui-exploration/.../ScheduleScreen.kt`：

- 以日期/星期为列或横向 tab，一屏并列多日卡片；Today 用主题色强调；可横滑切页，点击日程项进详情。
- KazumiNX已有七天bar、每天数量、今天、左右切日、只看追番、逐日空/加载态，这一块交互已较接近；缺的是每项视觉时间/集号等更丰富信息。

### 2.5 下载/缓存

`ui-download/...DownloadManagementScreen.kt`：

- 顶级 Downloads 是实际任务管理，不只是一个空入口；条目可从详情/播放器作为缓存目标加入，支持进度、管理、状态恢复。
- KazumiNX尚没有下载/缓存管理商业化完整流程，这是大功能，不建议用假进度条冒充。若排期应作为一个独立大波次（来源选择→下载队列→可播放本地缓存→清理）。

## 3. KazumiNX后续优先顺序建议

| 优先级 | 交互问题 | 可验收的具体行为 |
|---|---|---|
| P0 | 推荐首页没有“继续观看”动作闭环 | 在看状态且有未看完集的条目出现在推荐顶部；封面进详情，播放按钮直接进下一集并带历史进度；无在看条目显示一句空态；看完的条目自动移出 |
| P0 | 自动选源失败时只有错误文案 | 详情源区显示每源状态（搜索中/可用线路数/失败原因）；提供“手动查找/重试失败源”；手动选源记住并在下次自动优先，但失败可回退 |
| P0 | 媒体源选择信息不足 | 线路列表展示来源名、线路、集数，能按来源/清晰度/字幕过滤的框架先留数据结构；排除原因可展开，需由真实provider字段支撑不伪造 |
| P1 | 追番只有布尔开关 | 状态菜单至少支持 想看/在看/看过/搁置/抛弃；从“在看”回到详情后继续观看位置和下一集匹配；允许清回未收藏 |
| P1 | 详情标签只能看不能点 | 点击普通题材tag→搜索该tag并保留已选关键词为空；从结果返回保留来源页与焦点；过滤/NSFW类特殊tag不可误当普通标签 |
| P1 | 搜索只有历史无输入联想 | 输入≥2字符 debounce取建议，A选择即搜；取消/清空不误触历史一键回删；离线时保留历史而非弹错误占屏 |
| P2 | 日程单日内容仅标题 | 每个日程项展示放送时间/集号/来源，空态可重试；与追番过滤组合仍保持日期标题和数量正确 |
| P2 | 详情写评价/封面放大缺失 | 评价编辑前草稿确认；封面放大可B关闭恢复焦点；外链跳转前有明确提示（无浏览器时优雅拒绝） |
| P2 | 下载管理中心缺失 | 独立大功能：队列/暂停/恢复/删除确认/本地源播放；在未具备真实引擎前不显示假进度/假下载按钮 |

## 4. 不建议直接照搬

- Animeko Explore 的横向轮播依赖鼠标/触控横向滑动与自动轮播；Switch主要用摇杆/十字键，横向轮播会与D-pad焦点导航冲突。保留当前可读的响应式网格+明确翻页/滚动更稳妥，只借鉴它的**分区职责、More/Schedule入口、继续观看动作**。
- Animeko 的桌面多列宽屏布局、Material圆角、动态取色与KazumiNX的Metro直角方向不同；借鉴交互状态机而非复制视觉。
- Animeko需要登录的收藏、云同步、评论发布、第三方BT/网盘凭据等涉及账号与安全，不应为了“像”而先造本地假数据。

## 5. 本次产出与未完成项

- 已取得：Animeko桌面首页实拍、启动/关闭成功、Explore分区与空态/入口可见、参考源码对搜索依赖/自动选源/详情动作/日程/下载的定位。
- 未取得：Animeko详情→选集→播放实操、Kazumi任何现场截图。原因是 CUA对本机桌面应用的后台输入未引起界面跳转；Kazumi授权超时。后续若继续现场探索，需允许系统输入或在桌面手工把窗口置前并保持无人占用。
- 本文档是**交互差距与后续任务计划**，本轮未据此改代码或发布新版本。
