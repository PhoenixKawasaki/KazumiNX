# Kazumi → KazumiNX：Metro直角磁贴 UI 重构 · 第一轮（2026-12-21 23:25）

## 0. 用户方向

> “依照kazumi的UI设计细节，以windows8/10的metro直角磁铁设计语言为基础，完全重构目前的UI设计，但是保留switch深浅色模式的取色设置以及目前的交互逻辑。还有一些没完成的功能性移植在重构后继续进行推进，到明天早上7点前自主决策。”

方向从早期Material3软悬浮卡调整为：**保留Kazumi的信息层级与内容入口，以Windows 8/10 Metro直角磁贴重构外观；颜色只取Switch默认深/浅主题，交互ID和控制路径不变。**

## 1. 第一轮已落地

### 1.1 Switch默认色，不再赋予强调色预设

- 删除“我的→外观→强调色”整行及`accent-toggle`点击循环、`accentMode()`状态、`accent.txt`读写和`saveAccentPreference()`。
- 删除洋红/绿色/橙色预设常量。
- `accentColor()`直接取Borealis `brls/accent`；`onAccentColor()`直接取`brls/button/primary_enabled_text`。
- `syncBorealisThemeTokens()`不再重写accent/sidebar/button/slider/list/highlight，只保留OLED深色背景优化。
- 升级/已安装环境启动时删除遗留`accent.txt`，保证下一启动即回Switch默认蓝（浅）/青（深）。
- 保留：浅色/深色/跟随系统、OLED纯黑开关；它们仍取Switch默认调色来源。

### 1.2 Metro直角、扁平磁贴

- `ui_material.hpp`关键半径统一归零：`switchCardRadius=0`、`switchLogRowRadius=0`、`switchCoverRadius=0`、`chipRadius=0`、`actionChipRadius=0`、`headerActionRadius=0`。
- `main_activity.cpp`的C1筛选卡、C2/设置行、搜索框、海报卡、推荐列表卡、刷新/加载更多、搜索历史/热词chips全部直角无圆角浮雕。
- `detail_activity.cpp`的头部信息块、收藏主按钮、简介/制作/角色/相关/评论容器、标签、角色卡、关系卡、头像框全部直角。
- 所有自绘卡片/按钮取消可见outline：`outlineColor()`不再画在tile上，改为与填充同色；保留高亮焦点描边和原生可点击反馈。
- `log_activity.cpp`日志正文卡改raised直角面，正文字号从12→14（`kBodySmall`），保持紧凑但可读。
- 选中态从柔和pastel回到**Switch accent实心色块**：浅色系统蓝#314FEB底/白字，深色Switch青底/深字；未选中为中性填充磁贴。
- 卡片/入口以`surfaceRaisedColor()`为磁贴面；分组小标题用默认accent色，形成Metro式视觉索引。

### 1.3 Kazumi式导航磁贴

修改了已有emoji改动的Borealis子模块`library/lib/views/sidebar.cpp`（仅样式，不改变任何动作）：

- SidebarItem圆角/焦点圆角0；底部8px tile间距；焦点高亮不再覆盖填色，只保留描边。
- 非当前目的地：Windows默认按钮表面色（Light白、Dark中性灰）直角磁贴。
- 当前目的地：Switch accent实心磁贴 + `primary_enabled_text`文字；旧的左侧小竖条隐藏。
- 推荐/时间表/搜索/追番/我的标签、LB/RB切换、方向键焦点逻辑、控制器/触摸操作、ID全部保持。

### 1.4 字号与留白（按之前wiliwili对照的用户反馈收口）

- RowButton：标题17→**19**，副标题13→**15**，标题/副标题gap2→**3**，chevron22→**24**，行间距6→**8**。
- C1：paddingV7→**9**，行gap6→**8**，H16/Xgap8保持；字号使用上面19/15；3×3布局保持；实际截图九卡全部可读无截断标题，说明行更长更清楚。
- header action：104×34、font16、icon17、iconGap4——刷新和加载更多仍同token，刷新在标题行右、加载更多在最后一张番剧卡后的居中footer。
- typography token：`BodyMedium15→16`、`LabelMedium14→15`、`BodySmall13→14`。日志正文单独从12→14。
- 仍然保持所有现有ID、点击回调、默认焦点、方向键图、筛选状态机和77项回放。

## 2. 真机外观模拟（Eden，非mock）

- `docs/metro-refactor-20261221/metro_trending_light.png`：Light。白色直角导航磁贴，当前“推荐”为默认蓝实心；热门标签蓝色方块；海报白色直角面，去描边；刷新为浅蓝直角次按钮。
- `docs/metro-refactor-20261221/metro_trending_dark.png`：Dark。背景#2D2D2D，未选中导航灰磁贴，当前默认Switch青实心+深色字；海报深灰直角面，评价文字可读。
- `docs/metro-refactor-20261221/metro_search_filters_light.png`：真正release网络返回后滚/无结果态；放大后的C1九卡三角色仍齐全、3行完整、最近搜索标题可见；分组标题 accent色。
- `docs/metro-refactor-20261221/metro_profile_light.png`：无强调色行；外观只有深浅色主题、OLED纯黑；分区标题蓝色，行19/15字体清楚。

说明：截图取自已包含最终直角/字号/侧栏修复的release；最后只改了启动日志字符串和测试正则，不改变像素。

## 3. 回归与产物

- Host：**100% passed**。更新typography/shape/accent token断言；新增默认accent无预设断言由replay验证。
- Fixtures最终：`build-logs/v0.4/12/20261221-232235-899`
  - **77 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**。
  - 原“主题→OLED→强调色→图片加速”流程改为“主题→OLED→图片加速”；新增`[Replay] PASS switch default accent only`，并验证retired accent文件不被重建。
  - 最终`test_eden.ps1`按新`typography headline=30 title=19 body=16 label=15`及`Metro tile layout: sharp corners=0 ... colors=Switch default light/dark`校验。
- 最终产物：

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,393,017** | **`D87F6D27B725F94ADD04F38FEFBDAA92CCC8B144675E578B99EF8693E3CBE607`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,152,505 | `F3B05A2CFE7C288F53CEA93029A6795CC322C21CBCF8702A5CEF222F9B53BFF1` |
| `build-switch/KazumiNX-replay.nro` | 38,397,113 | `6CA291E313AB3206C3AA39278F983E1621207C2C4405747F35972FFBFB7486F3` |

- MTP检查最后为未连接，新包尚未部署Switch。真机仍需确认新字体/直角磁贴的观感、侧栏白/灰磁贴对比度、触屏命中。

## 4. 本轮边界 / 后续自主计划

本轮是“设计系统 + 主页/搜索外观”第一轮；不等于所有页面已经完成Metro审美验收。详情页/设置子页/播放器OSD/弹窗等还需要逐个实拍确认和继续消除原生圆角残留。功能性移植下一批在`docs/kazumi-overnight-roadmap-20261221.md`按价值/风险排序继续，直到2026-12-22 07:00前自主决策。

未改：Switch实际颜色原值、OLED纯黑选择、当前按钮ID/回调/筛选/分页/播放器控制逻辑、彩色emoji系统、网络和播放源逻辑。
