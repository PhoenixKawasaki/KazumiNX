# UI 选项色卡尺寸：实际运行截图红框标注（2026-12-21）

被测包：`build-switch/KazumiNX.nro`，SHA-256 `40656CB1ECB982C4C2036C0498C1A9E8229E86DAF6783DB855435AC890567DD0`。
在解锁的 Windows 桌面用 Eden GUI 启动**最终 release 包**逐页操作并截图（Eden 1706×1066 窗口，游戏内容 1920×1080）。
红框坐标来自实际截图像素包围盒；红/绿文字标签是后加的审计标注，不是应用 UI。
标记含义：**红色圆角框＝可能偏大的候选**（A 最可疑，B 次之，C 是整行卡一并统计；不是全部都必须改）；**绿色框＝尺寸合理对照**。本报告最初是标注阶段，当时没有修改尺寸；后续状态见下一段。

> **2026-12-21 后续状态：已正式实施。** 用户确认“除了A4其他全部修正”。最终生产源码已落实 A1–A3、B1–B5、C1–C4：详情选项/星期/历史词/热门词/热门标签使用紧凑 chip token；整行 RowButton/PlayerSettings 使用紧凑行 token。**A4（重新搜索/加载更多评论）按要求未改，仍为大胶囊**。最终包 SHA-256 `B87E452AFF20DE182C22BAAE34372A6A2DDC6922B11B0C4984E9CA3A9C27A475`。最终实机截图（绿=已改、红=A4保留）：[29_final_actual_detail_compact_a4_kept_annotated.png](ui-size-audit-20261221/29_final_actual_detail_compact_a4_kept_annotated.png)。本文中“预览/会回退/原包40656…”均为**实施前的历史样张记录**；最终实现与方框字调查见 `docs/kazumi-ui-compact-glyph-fix-20261221.md`。早先统一预览把 A4 也误缩了（当时共用 helper），最终实现已拆成两个 helper，A4明确保持旧规格。

原图目录：`build-logs/ui-size-audit-20261221/captures/`；标注成品：本目录的 11 张 PNG。
测试用 AppData 预置了 10 条真实番剧关键词作为搜索历史，以覆盖历史 chip 最多的状态；测试后恢复。

## 01 详情页：最可疑的 A 类选项胶囊

![详情选项胶囊红框](ui-size-audit-20261221/01_detail_option_chips_annotated.png)

- **A1 播放源选项 ×14（5行）**
- **A2 线路选项 ×3**（当前 cyfz；其它规则可见1–7个）
- **A3 选集选项 ×11（3行）**
- 三者共用：字号 **17**、padding **上下10 / 左右18**、margin right10 / bottom8、圆角 **20**，选中用 accent 填充。
- **A4 “重新搜索”** 不是选项但原先共享同一大胶囊；**最终实现按用户要求豁免，仍保持旧大胶囊**，另见 [11 “加载更多评论”](#11-同一大胶囊的另一处加载更多评论)与最终截图29。

## 02 时间表：星期选项

![时间表星期选项红框](ui-size-audit-20261221/02_calendar_weekdays_annotated.png)

- **B1 星期选项 ×7**：字号16、padding 10/18、圆角20；当前日用 accent 填充。7 个横排占掉整行宽度。

## 03 搜索历史 / 热门词 / 删除按钮

![搜索历史热门词红框](ui-size-audit-20261221/03_search_history_hot_annotated.png)

- **B2 搜索历史词条 ×10**：`makeSuggestionChip`，字号16、padding10/18、圆角20、右/下间距。
- **B3 “×”删除按钮 ×10**：`makeIconSuggestionChip`，padding10/14、字号16、圆角20；一个 X 也占约40px高的大胶囊。
- **B4 热门搜索词 ×5**：与历史词同一 `makeSuggestionChip`。
- **C2 同规格的整行操作 ×2**：上方红框为“清空最近搜索”“恢复默认筛选”，它们不是选项，但复用偏大的 RowButton 规格，仅作面积提醒。

## 04–05 搜索筛选：9 个整行值卡

![搜索筛选上半红框](ui-size-audit-20261221/04_search_filters_top_annotated.png)

![搜索筛选下半红框](ui-size-audit-20261221/05_search_filters_lower_annotated.png)

- **C1 搜索筛选值行 ×9**：排序方式、最低评分、年份、排名上限、排名下限、星期、星期2、标签、标签2。
- 共用 `makeRowButton`：标题字号19 / 副标题14、padding **14/20**、圆角16、margin bottom8；实测每行卡片约 **82～84px** 高（含间隔），9 行本身就很长。
- 04 图显示前5个（排序、评分、年份、排名上下限）；05 图向下翻后完整可见7个，两图有年份/排名/排名下限重叠，合并为9个。
- 鼠标/触控滚动与手柄焦点滚动都在真实 Eden 运行时验证可到达下方所有行；截图不是拼接假 UI。

## 06 我的 → 外观：整行选项卡

![外观整行选项红框](ui-size-audit-20261221/06_profile_appearance_rows_annotated.png)

- **C3 外观/图片选项 ×4**：深浅色主题、OLED纯黑、强调色、图片加速。
- 同样标题19 / 副标题14、padding14/20、圆角16；每个是约82px高的整行大卡。
- 下方“播放与弹幕设置”是导航动作行，不在4个选项内；没有红框。

## 07–08 播放与弹幕设置：12 张整行选项卡

> 计数更正：初版把 `makeSettingRow` 的函数定义/调用搜索也多算了一行；实际用户可操作行是 **12 行**。07/08 标注图已同步更正。

![播放设置上半红框](ui-size-audit-20261221/07_player_settings_top_annotated.png)

![播放设置下半红框](ui-size-audit-20261221/08_player_settings_lower_annotated.png)

- **C4 共12行的 `makeSettingRow`**：标题19/副标题14、padding14/20、圆角16、卡片高约82～84px（聚焦首行含青色外圈稍大，红框包住外圈）。
- 07 图（顶部）完整框出7行：音量-5%、音量+5%、静音、弹幕透明度、弹幕速度、弹幕字号、弹幕显示区域。
- 08 图（翻到下方）完整框出7行：弹幕字号、弹幕显示区域、亮度、弹幕源、跳过片头、跳过片尾、恢复默认设置；顶部露出的“弹幕速度”残边是滚动裁切，不是额外一行。
- 两图重叠“弹幕字号/弹幕显示区域”2行，合并去重后共 **12 行**。12 张全宽大卡是设置页滚动最长的直接原因。
- 07 图标签“本图前7行”，08图“后7行（与上图重叠2行）”，总唯一数12。

## 09 热门番组标签：本批里最小的候选

![热门标签红框](ui-size-audit-20261221/09_trending_tags_annotated.png)

- **B5 热门标签选项**：字号15、padding8/16、圆角18；单屏6个标签+“更多”共7个，整页16个标签+更多/回到热门合计17个逻辑按钮。
- 它已经比 A/B 其余更紧凑，红框较细表示**低优先/可最后再动**，不建议第一批直接缩到不可读。

## 10 绿色对照：详情页元数据小标签（正常尺寸）

![详情页小标签绿色对照](ui-size-audit-20261221/10_detail_small_tags_reference_annotated.png)

- 共 **12 个题材/年份标签**（+单独的 `+18` 文本未框）：字号 **13**、padding **4/10**、圆角 **12**、背景为 surfaceColor。
- 这些是尺寸合理基准，不建议一起改。可与 01 图中红色大胶囊对比。
- “加入追番”是单个主操作 CTA，也没有画红框/不算误用；它面积大是有意的视觉主按钮。

## 11 同一大胶囊的另一处：“加载更多评论”

![加载更多评论红框](ui-size-audit-20261221/11_detail_load_more_comments_annotated.png)

- **A4 复现**：评论底部“加载更多评论”原先同样调用 `makeChipButton`。最终实现已把选项改用 `makeOptionChipButton`，`makeChipButton` 专门留给 A4，因此**这两个动作按钮未缩小**。

## 图上数量与上一轮统计的对应

| 编号 | 图中可框实例 | 页面逻辑总数 | 结论 |
|---|---:|---:|---|
| A1–A3 | 28 | 28（当前cyfz；规则最多7线路时约32） | 优先改；详情页占最多 |
| A4 | 2（01的重新搜索 + 11的加载更多） | 2 | **用户要求不改，最终保留旧规格** |
| B1 | 7 | 7 | 与A一起缩 |
| B2/B3/B4 | 10/10/5 | 10/10/5（历史最多10） | B2/B3优先，B4可稍后 |
| B5 | 7（单屏） | 17逻辑按钮，16标签 | 最低优先，已较紧凑 |
| C1 | 04前5 + 05后7，去重9 | 9值行 | 若整行卡也嫌大：首要缩 |
| C2 | 2 | 仅搜索页清空/恢复默认2个（全站同类动作更多但非选项） | 顺带 compact |
| C3 | 4 | 4 | 中等；外观页整行可改compact |
| C4 | 07前7 + 08后7，去重12 | 12 | 播放设置极长；建议紧凑行 |
| 绿色对照 | 12 | 最多12+N | 保留，不建议改 |

## 建议（等待确认后再动代码）

1. 先给 A1–A3 定义新 compact option token（如字号15、padding 7/14、圆角16；实际值需截图回归微调）。
2. 同时收 B1 星期、B2/B3 历史词与删除X；B4/B5可后排。
3. C1/C3/C4属整行卡片，是否缩小取决于想要的视觉方向：若目标是紧凑设置，可单独做 `compactRowButton`（如 padding10/16，标题17，副标题13），保留主CTA/导航行不动。
4. 任何尺寸修改后都需用同样真实番剧+真实网络在 Eden 重新截这几个画面做前后对照，再看 720p 掌机模式是否仍可读、焦点框是否完整、触摸热区是否够。

## 12–13 详情页 A 类：当前红框 vs 预计修正样式（真实运行原型）

![详情页预计修正样式绿框](ui-size-audit-20261221/12_detail_proposed_compact_annotated.png)

![当前与预计修正并排对照](ui-size-audit-20261221/13_detail_before_after_side_by_side.png)

### 这两张图怎么来的

- 左/上图仍是最终发布包的**当前实际运行截图**（真实《学生会也有洞！》、真实 cyfz 线路）。
- 右/下图不是手绘假图，而是在**临时预览构建**里真的改了详情页样式 token，再用 Eden 启动真实 release 逻辑、联网打开同一番剧、同一 cyfz 自动选择后截的图：
  - `makeChipButton`: 字号 **17→15**、padding **10/18→7/14**、圆角 **20→16**、右/下间距 **10/8→8/6**；
  - 详情规则/播放源选项每行 **3→5** 个；
  - 选集列数 **4→6** 列（`episodeGridColumns(false)` 的预览值）。
- 预览用的修改已全部撤回并重新构建；最终 `build-switch/KazumiNX.nro` SHA-256 已核对恢复为原 `40656CB1…`，没有把临时列数/字号直接作为正式修复交付。
- 原始未标注的修正预览：`ui-size-audit-20261221/12_detail_proposed_compact.png`（Eden 实际运行截图）。

### 前后量化对照（同一真实页面/同一窗口）

| 项目 | 当前发布包 | 预计修正预览 | 变化 |
|---|---:|---:|---|
| A1 播放源选项14个 | 每行3→**5行** | 每行5→**3行** | 少2行 |
| A2 线路选项3个 | 1行 | 1行 | 个数不变，chip更矮 |
| A3 选集11个 | 每行4→**3行** | 每行6→**2行** | 少1行 |
| 单个chip外高（像素检测） | 约 **47–48px** | 约 **37–38px** | 约降9–10px / 约20% |
| 页面顶部首屏 | 只能看到线路+选集+露出第一排来源，全部14个源要滚动 | 从页首一张图即可看到3线路+11集+**全部14个来源** | A类全部同屏 |
| A4 重新搜索 | 大胶囊约52px高 | **未改：仍为大胶囊** | 最终实现拆出独立 helper，仅选项紧凑 |

图上绿色文字框是后加的审计标注（不是应用UI）；图中是早期统一预览，它误把 A4 也缩了。最终生产截图29显示 A4 已恢复/保持旧大胶囊，A1–A3仍紧凑。

### 原型边界

- 这一组是**A 类详情页方向**的对照样张；B/C 及其它类别已在下方给出同样的真实运行前后对照。
- 新视觉chip约37–38px高，比常见的44px触摸参考热区小；正式实现时应保留/外扩**透明触摸命中区到至少44px**，或选择略温和的 padding（如8/14）并实机验证。预览只比较视觉密度。
- 固定“每行5个来源/6个选集”仅对当前标题和这些短剧集标题的 preview 有效；正式实现建议按可用宽度/文本宽度自适应、过长省略，并回归掌机720p与桌面1920画面，避免长线路名溢出。
- 预览期间临时代码已回退，AppData已恢复，无Eden进程残留；原始最终发布包哈希一致。

## 全部类别的「预计修正样式」对照（统一紧凑原型，真实 Eden 运行）

在完成 A 类第一组预览之后，又做了一次**统一紧凑预览构建**，把同一方向扩展到 B1/B2/B3/B4/B5、C1/C2/C3/C4。下列是实施前的预览记录；最终实施保留了这些 B/C 规格，并纠正了预览中误缩 A4 的问题：

- 临时预览构建的 hash 为 `4B3E521E…`（仅用于截图，不交付）。
- 预览 token：
  - 小选项 chip：字号 **15**、padding **7/14**、圆角 **16**、右/下间距 **8/6**（星期、历史词、热门词、趋势标签、详情选项统一）。
  - X 删除图标：字号15、padding **7/12**、圆角16、间距8/6。
  - 整行 RowButton / PlayerSettings 设置行：标题 **17**、副标题 **13**、padding **10/16**、间距下6、圆角16、箭头22；原先分别19/14、14/20、8。
- 预览截完图后：原文件已从备份恢复、强制重新编译，最终 `build-switch/KazumiNX.nro` 的 SHA-256 已重新核对为原 **`40656CB1…`**；AppData 恢复、Eden 已停止。**正式包没有改样式。**
- 原始紧凑预览截图在 `ui-size-audit-20261221/raw_after_*.png`；各自带绿色框的 `*_proposed_compact_annotated.png` 和并排板 `*_before_after_side_by_side.png` 同目录。绿色是“修正原型”标注，不是已上线。

### B1 时间表 · 星期选项 ×7

![B1 current marked](ui-size-audit-20261221/02_calendar_weekdays_annotated.png)
![B1 proposed compact](ui-size-audit-20261221/14_calendar_proposed_compact_annotated.png)
![B1 before after](ui-size-audit-20261221/15_calendar_before_after_side_by_side.png)

- 当前：字号16、padding10/18、R20，像素检测单颗约 **47px** 高；7个把整行占得很满。
- 预计：字号15、padding7/14、R16，高约 **37px**，宽度也各自变窄；仍是7个一排，整排更短。
- 同屏效果：同样起始位置下，紧凑版下方还能完整多看到一部番剧卡（旧版第三张被底部裁切）。
- 原始紧凑截图：[raw_after_calendar.png](ui-size-audit-20261221/raw_after_calendar.png)

### B2/B3/B4 搜索历史词 ×10、X删除 ×10、热门词 ×5；C2 清空/恢复默认 ×2

![B2-B4 current marked](ui-size-audit-20261221/03_search_history_hot_annotated.png)
![B2-B4 proposed compact](ui-size-audit-20261221/16_search_suggestions_proposed_compact_annotated.png)
![B2-B4 before after](ui-size-audit-20261221/17_search_suggestions_before_after_side_by_side.png)

- 当前：词条 `makeSuggestionChip` 字号16、padding10/18、R20，约45px高；X图标 padding10/14、字号16，也约40–45px的大圆角；热门词同样。
- 预计：词条字号15/padding7/14/R16，高约 **36px**；X图标字号15/padding7/12/R16，约 **36px**；热门词同规格。
- 效果：10个历史词＋10个X按钮仍按每行两组排列，但整体明显更矮更窄；5个热门词、2个动作行与全部历史同屏更从容。**删掉 X 按钮“像一颗大药丸”的观感**。
- 同时，搜索页顶部“清空最近搜索 / 恢复默认筛选”是 RowButton：旧约 **82px** →新约 **67px**；不是选项，仅共享整行紧凑样式。
- 原始紧凑截图：[raw_after_search_suggestions.png](ui-size-audit-20261221/raw_after_search_suggestions.png)

### C1 搜索筛选值行 ×9（+同规格搜索框/动作行）

#### 顶部首屏

![C1 current top marked](ui-size-audit-20261221/04_search_filters_top_annotated.png)
![C1 proposed top compact](ui-size-audit-20261221/18_search_filters_top_proposed_compact_annotated.png)
![C1 top before after](ui-size-audit-20261221/20_search_filters_top_before_after_side_by_side.png)

- 当前：标题19/副标题14、padding14/20、R16，约 **82–84px/行**；首屏只能完整看到 **5** 个筛选器（排序、最低评分、年份、排名、排名下限）。
- 预计：标题17/副标题13、padding10/16、R16，约 **66–68px/行**；首屏能完整看到 **6** 个（排序、最低评分、年份、排名、排名下限、星期），还露出第7个顶部。
- 原始紧凑截图：[raw_after_search_filters_top.png](ui-size-audit-20261221/raw_after_search_filters_top.png)

#### 向下翻后的下半段

![C1 current lower marked](ui-size-audit-20261221/05_search_filters_lower_annotated.png)
![C1 proposed lower compact](ui-size-audit-20261221/19_search_filters_lower_proposed_compact_annotated.png)
![C1 lower before after](ui-size-audit-20261221/20b_search_filters_lower_before_after_side_by_side.png)

- 当前：向下翻后一屏完整显示 **7 个筛选值行**（上方/下方有滚动残边）。
- 预计：向下翻后一屏完整显示 **8 行**（排名、排名下限、星期、星期2、标签、标签2 + 清空、恢复默认两个动作行）；全部筛选仍是9项，没删功能。
- 原始紧凑截图：[raw_after_search_filters_lower.png](ui-size-audit-20261221/raw_after_search_filters_lower.png)

### C3 我的 → 外观 / 图片 整行选项 ×4

![C3 current marked](ui-size-audit-20261221/06_profile_appearance_rows_annotated.png)
![C3 proposed compact](ui-size-audit-20261221/21_profile_proposed_compact_annotated.png)
![C3 before after](ui-size-audit-20261221/22_profile_before_after_side_by_side.png)

- 当前：深浅主题、OLED纯黑、强调色、图片加速4张卡各约 **82px** 高；下方只看到导航行和“应用”标题。
- 预计：标题17/副13/padding10/16，每卡约 **66px**（少约16px）；同屏还能完整看到播放设置导航与“运行日志”row。
- 导航行也随全局 RowButton 变矮，但主“加入追番”CTA没有改。
- 原始紧凑截图：[raw_after_profile.png](ui-size-audit-20261221/raw_after_profile.png)

### C4 播放与弹幕设置：真实为12行（之前计成13，已更正）

#### 顶部首屏

![C4 current top marked](ui-size-audit-20261221/07_player_settings_top_annotated.png)
![C4 proposed top compact](ui-size-audit-20261221/23_player_settings_top_proposed_compact_annotated.png)
![C4 top before after](ui-size-audit-20261221/25_player_settings_top_before_after_side_by_side.png)

- 当前：前 **7 行**完整可见（音量-、音量+、静音、透明度、速度、字号、显示区域），卡高约82–84px。
- 预计：前 **8 行**完整可见（多出“亮度”，并露出第9行弹幕源），卡高约 **66px**。
- 复核修正：源码实际有 **12 次** `makeSettingRow` 调用（之前 grep 把函数定义多算一行）。现在12张正确；两图重叠计数为：顶部8 + 下方9 − 重叠5 = **12**。

#### 向下翻后的下半段

![C4 current lower marked](ui-size-audit-20261221/08_player_settings_lower_annotated.png)
![C4 proposed lower compact](ui-size-audit-20261221/24_player_settings_lower_proposed_compact_annotated.png)
![C4 lower before after](ui-size-audit-20261221/26_player_settings_lower_before_after_side_by_side.png)

- 当前：向下翻后完整看到 **7 行**（字号、区域、亮度、弹幕源、跳过片头、跳过片尾、恢复默认）；速度只露残边。
- 预计：向下翻后完整看到 **9 行**（透明度、速度、字号、区域、亮度、弹幕源、跳过片头、跳过片尾、恢复默认）。
- 原始紧凑截图：[raw_after_player_settings_top.png](ui-size-audit-20261221/raw_after_player_settings_top.png)、[raw_after_player_settings_lower.png](ui-size-audit-20261221/raw_after_player_settings_lower.png)

### B5 热门番组标签：小幅收紧（可选）

![B5 current marked](ui-size-audit-20261221/09_trending_tags_annotated.png)
![B5 proposed compact](ui-size-audit-20261221/27_trending_tags_proposed_compact_annotated.png)
![B5 before after](ui-size-audit-20261221/28_trending_tags_before_after_side_by_side.png)

- 当前：字号15、padding8/16、R18，高约 **39–40px**；这已经是最小、最合理的一组。
- 预计：统一到7/14/R16后高约 **37px**，只减约2px；改善有限，**可以不改**，不要为了统一而牺牲可读性。
- 原始紧凑截图：[raw_after_trending.png](ui-size-audit-20261221/raw_after_trending.png)

### D 类正常基准（不变）

- 详情元数据小标签仍为字号13、padding4/10、R12，见 [10_detail_small_tags_reference_annotated.png](ui-size-audit-20261221/10_detail_small_tags_reference_annotated.png)。绿色对照图已经是建议保留的尺寸；不做 after。
- 主操作“加入追番”仍保持原样，不是选项胶囊；A4 的两个大胶囊动作按钮随 helper 缩小。

## 全类别修正前后汇总

| 类别 | 实际数量 | 当前视觉 | 预计紧凑后 | 同屏效果 | 建议 |
|---|---:|---|---|---|---|
| A1 详情播放源 | 14个逻辑选项 | 字号17 / padding10·18 / R20，约47px，5行 | 字号15 / padding7·14 / R16，约37–38px，5个/行→3行 | 顶部即可看到全部14个 | **优先改** |
| A2 详情线路 | 当前3（可1–7） | 同上，1行 | 同上，1行 | 更矮更短 | **优先改** |
| A3 选集 | 当前11（每页≤50） | 4列3行 | 6列2行 | 高度少一行 | **优先改** |
| A4 重新搜索/加载更多 | 2处动作 | 约52px大胶囊 | **最终未改**（预览曾误缩） | 按用户要求保持 | **豁免** |
| B1 时间表星期 | 7 | 字号16 /10·18 /R20，约47px | 15 /7·14 /R16，约37px | 一排更短，多露下一卡 | 优先一起改 |
| B2 历史词 | 最多10 | 16 /10·18 /R20，约45px | 15 /7·14 /R16，约36px | 更窄更矮 | 一起改 |
| B3 X删除 | 最多10 | padding10·14/字号16，约40–45px | padding7·12/字号15/R16，约36px | 不再大药丸 | 一起改 |
| B4 热门词 | 5 | 同B2大 | 同B2紧凑 | 一排更短 | 随共享helper改 |
| B5 热门标签 | 单屏7/逻辑17 | 15 /8·16 /R18，约39–40px | 15 /7·14 /R16，约37px | 仅-2px | 可不动 |
| C1 搜索筛选值行 | 9 | 字号19/副14 /14·20 /R16，约82–84px | 17/13 /10·16 /R16，约66–68px | 首屏5→6完整；下半屏7→8完整 | 若整行卡也偏大：先改 |
| C2 清空/恢复动作 | 搜索页2 + 其它RowActions | 同C1约82px | 约67px | 更紧凑 | 随helper改 |
| C3 外观/图片选项 | 4 | 约82px/卡 | 约66px/卡 | 导航+日志也进首屏 | 建议改 |
| C4 播放设置 | **12**（更正） | 约82–84px/行，首屏7行 | 约66px/行，首屏8行；“向下翻”一屏9行 | 明显减少滚动 | 建议改 |
| D 元数据标签 | 最多12+N | 13px /4·10 /R12 | 不变 | 正常基准 | 不改 |

## 统一原型的边界/待确认

- 这一节是同一套预览 token 的视觉方向稿（实施前历史记录）；其 B/C 规格现已正式合入，A4例外未缩。当前最终包哈希见文首 `B87E…`。
- 紧凑后按钮视觉高 A/B 约36–38px、整行约66–68px。触摸操作建议外扩透明命中区至至少44px（按钮）并保留行高足够触控；最终需真机掌机/触摸验证。
- 不把每行个数写死：A 类预览用了“来源5个/行、选集6列”，C 类卡片仍全宽；正式实现应按可用宽度自适应、过长省略。fixed columns需回归其它番剧/长标题/掌机720p。
- B5最终也按统一token小幅收紧；A4“加载更多评论”与“重新搜索”最终都保留原大胶囊，这与预览截图不同（预览时共享 helper 被误缩），以最终生产截图29与源码为准。
