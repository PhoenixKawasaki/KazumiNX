# 搜索筛选 C1 三行卡 + 顶部“加载更多｜刷新”按钮：实装与 Eden 验收（2026-12-21 晚）

> **2026-12-21 22:10 布局修订：** 用户随后明确“加载更多的按钮应该在番剧卡片下面”。当前构建已将`trending-load-more`移出标题行，居中放在最后一行海报卡之后；标题行右上只保留`刷新`。新包、实机Eden截图与回归见 `docs/kazumi-loadmore-footer-fix-20261221.md`。本页保留的是上一版`944F…`实现记录，其中“加载更多在刷新左侧”的描述已被本次修订取代。

## 0. 结果

按用户追加要求已完成正式源码落地：

1. **C1 搜索筛选从9张单列整行双行卡 → 3行×3列共9张紧凑卡**。
   - 黄色/白卡字号保持标题17、副标题13；仅切三列、收紧纵向padding与间距。
   - 旧9项块约686px，新三行块实测约203px，**压缩约483px／约70%**。
   - 9项＋2个原操作按钮＋最近搜索＋热门搜索标题都在当前首屏截图可见。
2. **“加载更多”变成显式按钮，放在“刷新”左边；两者大小相同**。
   - 两个都是标题行右侧的 icon pill，实测截图均约**132×45px**（布局token：100×32，圆角16）。
   - “加载更多”为实心主色，在左；“刷新”为浅色 tonal，在右。
3. 原状态栏里的 `· A/点此更多` 已移除，`trending-status` 变为纯信息 Label，不再可聚焦/点击。
4. `刷新时间表`同样从独立整行改为标题行右侧“刷新”pill；保留星期条作为默认焦点。

最终正式包：**38,366,189 B**，SHA-256 **`944F7F3F6C27CC2D63D54793A6EA8E85177D45988494A4758BF031D5397A7633`**。

![C1 实装前后实机对比](search-refresh-implemented-20261221/c1_actual_before_after.png)

![刷新/加载更多按钮实装前后实机对比](search-refresh-implemented-20261221/refresh_trending_actual_before_after.png)

## 1. C1：三行×三列实际布局

**行顺序（也是焦点顺序）**

```text
[排序方式：相关度]   [最低评分：不限]  [年份：不限]
[排名：不限]         [排名下限：不限]  [星期：不限]
[星期2：不限]        [标签：不限]      [标签2：不限]
```

- 每张卡仍显示“字段名：当前值”＋一行更短的备选说明；9个ID、点击循环逻辑、持久化与摘要完全保留。
- 窄卡副说明改为短版：
  - 排序：`相关度 / 热度 / 排行 / 评分`
  - 评分：`不限 / 7.0+ / 8.0+`
  - 年份：`不限 / 2026 / 2025 / 2024`
  - 排名上限：`上限：不限 / 1000 / 500 / 100`
  - 排名下限：`下限：不限 / 100 / 500 / 1000`
  - 星期：`首播：不限 / 周一至周日`
  - 星期2：`与星期1同时满足`
  - 标签：`日常 / 原创 / 校园 / 搞笑…`（窄卡里循环到全部标签的逻辑不变，提示只展示前几项）
  - 标签2：`与标签1同时满足`

### 源码

- `src/core/ui_material.hpp`新增：`filterCardPaddingV=7`、`filterCardPaddingH=16`、`filterCardGapX=8`、`filterCardGapY=6`、`filterChevronGap=6`、`filterChevronFontSize=18`。
- `src/pages/main_activity.cpp`新增`makeSearchFilterCard(...)`：复用现surface/border/focus样式，卡片`grow=1/shrink=1/width=0`等分三列；文字单行，右侧小chevron；圆角沿用`switchCardRadius=16`。
- `buildSearchTab`用`filterRow1..3`三行承载9项。两个C2操作行和后续区块保持原规格，没有全局缩其它RowButton。
- 方向键显式路由：
  - 左右：同行相邻卡；
  - 上下：同列相邻卡；
  - 第一行：排序→评分→年份；第二行：排名上限→下限→星期；第三行：星期2→标签→标签2。
  - 到边缘后由Borealis默认邻接处理；未把9卡变成一条线性列表。

### 实测几何（1706×1066 Eden窗口）

- 实测新卡（含边）高约**64px**，三行顶部约y424/y493/y563，行距约**5–6px**。
- 三行整体y424–626，约**203px**。
- 旧版每张66–67px，顶部间距约77px，9项约686px。
- 即实际节省约**483px /70%**，比此前“1主＋4双列”示意还紧凑。
- 新截图里依次可见：全部9张筛选卡→原有“清空最近搜索”“恢复默认筛选”→最近搜索词→“热门搜索”标题。
- 实际截图时真实搜索仍在进行，所以状态显示“正在搜索「日常」…”，这不是布局失败。

## 2. 顶部按钮：加载更多（左）＋刷新（右）

### 源码

- `src/core/ui_material.hpp`新增：`headerActionWidth=100`、`headerActionHeight=32`、`headerActionRadius=16`、`headerActionFontSize=15`、`headerActionIconFontSize=16`、`headerActionIconGap=4`、`headerActionSpacing=8`。
- `src/core/ui_icons.hpp`新增Material Icons codepoint：`kRefresh=0xE5D5`、`kExpandMore=0xE5CF`。
- `src/pages/main_activity.cpp`：
  - `makePageHeadingRow(title)`：标题Label `grow=1`，右侧可挂动作；
  - `makeHeaderAction(id,text,icon,primary,onClick)`：固定宽高/圆角、图标+文字、控制器click与触摸tap；
  - `mixColor(...)`：浅色tonal按钮由accent与surfaceRaised/outline混合，跟随主题/OLED/强调色切换；
  - 主色`加载更多`用accent背景+onAccent文字；次动作`刷新`用12% accent tonal背景+accent文字。
- Trending：
  - 新增`trending-load-more`（primary，在左）；
  - 保留`refresh-trending`（tonal，在右）作为原默认焦点入口（嵌套heading row default index2，root default index0）；
  - `trendingMoreButton_`现在真正指向显式按钮：开始加载/无下一页GONE，加载成功且`trendingHasMore_`时VISIBLE；append失败保留hasMore则恢复显示供重试。
  - 点击回调仍打日志`Trending touch load more`并调用`refreshTrending(true)`，已有LSB肩键快捷动作保留。
  - 状态文案去掉`A/点此更多`；append失败改为“请再次点「加载更多」”，初次失败改为“请点「刷新」重试”。
- Calendar：
  - `刷新时间表`整行删除，header row右侧新增`refresh-calendar` tonal pill，回调`refreshCalendar()`；
  - `calendarHeading->setDefaultFocusedIndex(1)`保留刷新为header内入口，root默认焦点仍为原星期条(index1)，不让刷新抢占初始焦点。
- 页面标题字与按钮在同一个横排居中，无额外垂直行。

### 实测

- 新版截图按钮：加载更多x≈1392–1523、刷新x≈1536–1667，各约**132px宽**；中间约12px；两者纵向均y≈200–244，约**45px高**。**同尺寸成立、左边是加载更多。**
- 海报区由旧截图顶部约y421上移到新截图约y344，**释放约77px**；第二行海报露出高度从约100px增加到约176px（窗口底栏截断前）。
- 状态行现在为`已加载 20 部热门番组 · A 详情`，没有“点此更多”伪链接/焦点。
- 实际截图：`docs/search-refresh-implemented-20261221/actual_trending.png`。
- 聚焦环实测：`actual_calendar.png`中刷新pill获得青绿色焦点描边；`actual_calendar2.png`为切换后无焦点计划表页，标题右侧只保留同尺寸刷新pill。
- 时间表也因删除整行，首个放送卡片从更靠上位置开始，屏幕内多露出内容；封面灰色是刚切tab尚未加载完成，不是本次改动导致。

## 3. 测试与回归

- Host单测：**100% passed**。新增tokens/icon codepoint断言；旧行/option/A4 tokens断言保留。
- `tests/ui_replay.cpp`：
  - Trending载入更多从旧`giveFocus(trending-status)+A`改为`giveFocus(trending-load-more)+A`，继续验证追加后聚焦`subject-972`；后续refresh仍通过`refresh-trending`。
  - Search C1按新三行网格真实走方向键：排序→RIGHT评分→RIGHT年份→DOWN星期→LEFT排名下限→LEFT排名→DOWN星期2→RIGHT标签→RIGHT标签2，再验证reset等；全部动作值、摘要、清空历史保持一致。
- fixtures：`build-logs/v0.4/08/20261221-205716-335`
  - 新fixtures包hash `78C7F31F4594EAE40E11D482E0E7C8ABBB941F48508CF519D5E38AC826DBCB15`
  - **77 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**。
  - 日志显示新`trending-load-more`得到焦点并由A触发：`[Replay] PASS trending touch load more -> brls::Box (id="subject-972")`；refresh仍PASS；新C1路径9项全部PASS。
- 最终release在Eden实际启动并截图：hot list真实加载20项；搜索页实际搜索也打开（加载中截图）；时间表通过R肩键切tab成功。
- 测试后已停Eden、清除start marker、恢复AppData备份。硬件限制档未重新跑（本轮是普通配置）；MTP仍未连接，真机未部署。

## 4. 最终产物

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,366,189 B** | **`944F7F3F6C27CC2D63D54793A6EA8E85177D45988494A4758BF031D5397A7633`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,125,677 B | `78C7F31F4594EAE40E11D482E0E7C8ABBB941F48508CF519D5E38AC826DBCB15` |
| `build-switch/KazumiNX-replay.nro` | 38,370,285 B | `D979111ABF42C496158BC3C5F60269D11FF8A5D941848814CC62FF18BCF621E1` |

正式包比前一版38,362,093 B增加4,096 B；没有新增资源atlas/字体。

## 5. 风险 / 待真机

- 三列卡副说明已为短版，中文/英文实际在Eden字体下都未溢出；Switch真实共享字体宽度、最长本地化文案仍需真机确认。
- 标题行两个32logical高pill在Switch720p handheld下约43px截图等效，仍建议真机确认触摸舒适度；未额外做透明44px热区外扩（当前应用既有compact chips也同量级）。
- 色值随主题动态混合；本轮实机截图验证浅色主题与焦点环，深色/OLED/强调色继承同一token，未逐一截图。
- 加载更多loading时隐藏；如果用户在append请求中继续按LSB快捷键，代码仍守卫`trendingLoading_`不会重复请求。
- `刷新时间表`的视觉/绑定已编译并实机显示，但标准77项没有专门点击`refresh-calendar`的断言；`refresh-trending`和`trending-load-more`均有自动路径验证。若需100%点击覆盖，可后续补一个fixture step。

## 6. 证据

- `docs/search-refresh-implemented-20261221/c1_actual_before_after.png`
- `docs/search-refresh-implemented-20261221/refresh_trending_actual_before_after.png`
- `docs/search-refresh-implemented-20261221/actual_search_filters.png`
- `docs/search-refresh-implemented-20261221/actual_trending.png`
- `docs/search-refresh-implemented-20261221/actual_calendar.png`（聚焦态的刷新pill）
- `docs/search-refresh-implemented-20261221/actual_calendar2.png`（无焦点时间表）
- `docs/search-refresh-implemented-20261221/final_runlog.txt`
- 之前仅方案的示意/报告：`docs/search-refresh-compact-proposal-20261221/`、`docs/kazumi-search-refresh-compact-proposal-20261221.md`（已被本次实装取代，原图保留作过程记录）。
