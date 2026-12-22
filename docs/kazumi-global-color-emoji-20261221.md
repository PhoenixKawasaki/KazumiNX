# 全局彩色 emoji 落地：Borealis Label 混合排版 + Eden 模拟器验收（2026-12-21 晚）

> **后续已补复合序列：** `docs/kazumi-composite-emoji-20261221.md`。同一套混合排版现在同时支持肤色、国旗、ZWJ、keycap、tag国旗等 2563 条规范多码点序列，弹幕也统一使用同一个最长匹配/呈现解析器。最终 release 改为 **`D38E54DF…`** 38,362,093 B。本文 `AB4FBA41…` 是仅单码点阶段报告；其中“仍有限制：单码点/肤色/旗帜未支持”等边界已被后续取代。

## 0. 结论

**已落地并完成 Eden 模拟器验证。** 现在不是只有弹幕彩色：应用内所有通过 Borealis `Label` 绘制的 UI 文本都会走彩色 emoji 路径，包括普通标题/说明、左中右对齐、单行截断、自动换行、滚动动画，以及原生 `brls::Button` 内部的 Label。纯文字 Label 继续走原 NanoVG 路径。

最终真实截图：`docs/global-color-emoji-20261221/global_label_lab_initial.png`（fixtures 包，Eden 1706×1066 窗口）。

![全局彩色 emoji Label 验收页（初始帧）](global-color-emoji-20261221/global_label_lab_initial.png)

## 1. 改动

### 1.1 通用 Borealis 彩色文本模块（新增）

- `third_party/borealis/library/include/borealis/core/color_emoji_text.hpp`
- `third_party/borealis/library/lib/core/color_emoji_text.cpp`

提供与弹幕无关的通用能力：

- `setAtlas(...)`：由应用在加载已有 Noto Color Emoji atlas 后注册 texture、cell/列数、码点表、text-default 表。
- `nextUnit(text, pos)`：UTF-8 解码、查图集、处理 VS16/VS15，返回普通文字或是带 atlas index 的彩色 unit。颜色符与文字符不拆开。
- `measureLine(vg,text,fontSize)`：普通连续段使用 `nvgTextBounds` 的逻辑 advance；彩色 unit 使用 `fontSize*1.15`。返回 width + hasColor。
- `drawLine(vg,text,leftX,baselineY,fontSize,color)`：普通段 `nvgText`；彩色段 `nvgImagePattern` 取 atlas cell（size=`fontSize*1.08`）。用 `nvgTextMetrics` 计算基线、灰字用调用者字体颜色、图案仅继承 alpha、不改彩色 RGB。
- `wrapLines(vg,text,fontSize,maxWidth)`：只对含彩色 emoji 的 Label 使用；按实际混合宽度贪心折行，中文/emoji 可断行，英文词尽量保完整，显式换行保留。
- 纯文字不调用这些逻辑，因此原来的 Yoga 测量、行高、省略号、滚动动画都没有被改路径。

当前 1442 个单码点 atlas、布局和磁盘文件均未变，**未新增资源、未增加显存**。

### 1.2 Unicode 呈现选择

新增生成表：`src/core/color_emoji_presentation.hpp`

- 基于 Unicode 15.0 `Emoji_Presentation`（开发机 `regex` 包读取属性，脚本 `build-logs/emoji-color-assets/generate_presentation.py`）。
- 1442 atlas 码点里 **1228 个默认彩色呈现**（😁😂🎉🐱✊…），**214 个默认文字呈现**（© ® ™ ❤ ▶ …）。
- 通用 Label 路径：
  - 默认彩色符号无 VS 也彩色；
  - 默认文字符号没有 selector 就由普通字体显示（不再把版权符号 © 意外画成大彩色图标）；
  - `U+FE0F` VS16 紧跟支持的基字符 → 彩色 unit，并消费 selector；
  - `U+FE0E` VS15 → 文本呈现；
  - 无图集字符保持普通文字。
- 这次只改 Label 的通用路径；弹幕原来的彩色/净化行为保持既有最终包不变。

### 1.3 Label 集成（修改 Borealis `label.cpp`）

`third_party/borealis/library/lib/views/label.cpp` 增加约139行；差异补丁保存在 `docs/patches/borealis-global-color-emoji-label.patch`。

1. **测量 `labelMeasureFunc`**
   - 若 `ColorEmojiText::ready() && containsEmoji(fullText)` → `requiredWidth = measureLine(...).width - 0.5f`。
   - 需要 wrap 时用 `wrapLines(...)` 行数 × `lineh × lineHeight` 计算需要的 height，替代纯文本的 `nvgTextBoxBounds` 分支。
   - 其它 Label 仍用原宽高算法。
2. **onLayout 截断**
   - 含 emoji 的 Label：逐 unit 试算 `prefix + ELLIPSIS` 的混合宽度，超过实际 width 就在 unit 边界前截断并加 `…`，不会把 emoji 半截拆开或把字节截坏。
   - 纯文本仍用 `nvgTextGlyphPositions`。
3. **draw 普通单行/截断**
   - 计算总混合宽度，LEFT/CENTER/RIGHT 的 x 起点按实际 mixed advance；竖向根据 Label 原 VerticalAlign 和 `nvgTextMetrics` ascender/descender 求 baseline。
   - `drawLine` 最终统一以 `NVG_ALIGN_LEFT|NVG_ALIGN_BASELINE` 绘制普通段并插入彩色 sprite，和同字号中文基线对齐。
4. **draw 自动换行**
   - 用 `wrapLines` 得各行，逐行单独做左/中/右对齐并用 `lineh*lineHeight` 推进；
   - baseline 使用该行 top + ascender，首行/末行均在 Label 原高度内。
5. **draw 滚动动画**
   - `setAnimated(true)` 的溢出 Label 仍用原 `scrollingAnimation` 和 `requiredWidth + spacing`；
   - 第一份及循环第二份文本都通过混合绘制；截断区域仍由原 scissor 控制。
6. **光标安全**
   - 当前应用没有可编辑 `TextInput/Label`；如果以后有活动编辑光标，含 emoji 的 Label 将保留旧单色字体路径，避免错误的光标字节位置。这是唯一明示未接入的 Borealis 可编辑模式。

### 1.4 注册与测试入口

- `src/view/color_emoji_atlas.cpp`：成功加载纹理后调用
  `brls::ColorEmojiText::instance().setAtlas(...)`，传入同一份彩色 atlas、`color_emoji::kCodepoints`、`color_emoji::kTextDefaultCodepoints`。
- `src/main.cpp`：加载 monochrome/color atlas 后注册通用路径；正式包同样启用。
- 新增 fixtures-only 验收入口：
  - `src/pages/emoji_preview_activity.hpp/.cpp`
  - 只有 `KAZUMINX_FIXTURES` 且 AppData 中有 `sdmc:/switch/KazumiNX/start_emoji_lab.txt` 时打开；此时暂停 `replayFrame` 自动输入以稳定截图。
  - 正式包不读取该 marker，不改变正常导航；`CMakeLists.txt` 将该 marker 的宏只赋给 fixtures 的 main/ui_replay/preview 源文件。
- `tests/test_core.cpp`：新增默认文字呈现表断言（© ❤ 为 text-default；😁 ✊ U+1FAEA 不是），现有字体净化/覆盖断言保持通过。

## 2. Eden 模拟器验证

### 2.1 测试页面

fixtures 包的 `EmojiPreviewActivity` 是普通 Borealis Activity，全部使用真实的 `brls::Label` / `brls::Button`（不是自绘 demo canvas）。页面含 8 组：

1. 普通单行左对齐：中文、ASCII 与彩色 emoji 混排；
2. `HorizontalAlign::CENTER`：整行宽度100%；
3. `HorizontalAlign::RIGHT`：行尾彩色 emoji；
4. Unicode 呈现选择：`© 文本；©️ 彩色；™ 文本；™️ 彩色；❤ 文本；❤️ 彩色；‼ 文本；‼️ 彩色`；
5. `setSingleLine(true)` 固定宽度950 → 截断+省略号；
6. `setWidth(980)` 自动换行、固定 lineHeight；
7. 超宽单行、`setAnimated(true)` 滚动；
8. 原生 `brls::Button`（其内部使用 Label）。

### 2.2 观察结果

- 标题/正文/按钮里的 😁😂🎉🐱🦋🐘🦉✋❤️😭🔥 etc **均为 Noto Color Emoji 彩色位图**，中文保持原 CJK 字体。
- CENTER 行实测亮像素范围 x=676..1026（截图宽1706，中心851）；RIGHT 行 x=1182..1641，右边界在 padding 内；说明混用宽度已计入布局。
- 截断行在“到此一游😁后面还有很多文字需要省略号截断，绝不能越过右侧边界…”结束并显示正常 `…`，不越界、不拆 emoji。
- 自动换行实际成功出现3行，行内 emoji 和中文不重叠；英文 `English words stay together alongside` 跨行断在词间。
- 动画：初始帧（`global_label_lab_initial.png`）滚动 Label 已到尾部，只显示结尾文字；几秒后 `global_label_lab_scrolled.png` 显示滚动至开头“滚动动画：过长标题应完整滚动 😁😂🎉🐱🦋🐘🦉 后面还有…”——证明带 emoji 的 Label 正在连续滚动，宽度/循环位置正确。
- 呈现选择截图放大 `presentation_selector_zoom.png`：©/™/❤/‼ 不带 VS 时是白色文字字形；带 VS16 的对应项是彩色 atlas 图形（© 和 ™ 的 Noto 设计本身是灰/彩色徽标，和普通文本字形可区分；❤ 红心、‼ 红双叹号明确彩色）。
- Button 截图：焦点粉框在原生按钮上，按钮内部的标签及彩色 emoji 正常显示，说明并非只绕过 Label 的 Lab 特例。
- 初始预览运行日志 `docs/global-color-emoji-20261221/emoji_lab_runlog.txt`：`Emoji font loaded=1`、`Color emoji atlas loaded=1`、`[EmojiLab] global Label preview ready`、`opening global Label preview (replay paused)`；App focus 落在 `emoji-lab-button`。没有 terminate/unknown exception。
- 正式 release 也实际启动Eden一张热门页截图：`build-logs/p05-global-emoji-20261221/real/000_start.png`，普通中文标题/标签布局正常，日志 `EmojiLab` marker未启用（正式包无此入口），`MainActivity pushed`。说明纯文本 Label 回到原路径、无视觉回归。

### 2.3 自动回归

- 主机单测：**100% passed**（含新增呈现选择断言）。
- fixtures：`build-logs/v0.4/05/20261221-162550-786`
  - package hash `52F9F5ED17733556929CC960C6E1EF6A2C11264056E395068D6E61E6C284B1F4`，与最终 fixtures 包一致。
  - **77 PASS / 0 FAIL / mpv shutdown done / 纹理0**。
  - 这77项覆盖现有推荐/搜索/详情/收藏/播放器/设置/日志等大量普通 Label 路径，证明新增分支未破坏纯文本 UI。
- 测试后已删除 `start_emoji_lab.txt`、停止 Eden、恢复 AppData 备份。MTP仍未连接，未部署真机。

## 3. 最终产物

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **33,951,373 B** | **`AB4FBA4108B1226D4CBC01339A5BE3EE0A529C3B8B2C4EC1EDA00DA8DC23D37D`** |
| `build-switch/KazumiNX-fixtures.nro` | 31,710,861 B | `52F9F5ED17733556929CC960C6E1EF6A2C11264056E395068D6E61E6C284B1F4` |
| `build-switch/KazumiNX-replay.nro` | 33,955,469 B | `EF2356F75A1AE7BE24A37C39B6C3FF1604E089E6C18C8287788683D7DBACEF4D` |

- 相比上一彩色弹幕包 `7991A4EF…`（33,947,277 B），正式包仅增加 **4,096 B** 代码/对齐大小；图集资源无新增（仍是2.37 MB color PNG + 0.51 MB shadow PNG）。
- `third_party/borealis` 是子模块。本轮新增 `library/include/borealis/core/color_emoji_text.hpp`、`library/lib/core/color_emoji_text.cpp`，并修改 `library/lib/views/label.cpp`。这些位于当前工作树，尚未整理成上游 commit；补丁文件只含 `label.cpp` 的 tracked diff，新模块文件是本报告列出的实际路径。

## 4. 仍有限制

- **单码点彩色**：当前全局与弹幕一样，支持 atlas 内单码点及基字符+VS16/VS15。肤色 modifier 会作为独立码点/独立图案；旗帜 regional pair、ZWJ 家庭/职业序列、keycap、tag flag 还没有序列 shaping/最长匹配，不能保证呈现为单个彩色图案。本轮的“全局”指所有 Label 的绘制/排版路径，不代表所有 Unicode emoji 序列已完整支持。
- **活动编辑光标**：若未来启用可编辑 Label，为保持光标正确暂只走旧字体/单色 fallback；当前 KazumiNX 没有此控件。
- 两张 RGBA atlas 常驻约26 MiB，这是上一轮已注明的真机内存风险；本轮未增加显存，Eden运行正常，Switch实机仍未验证。
- Borealis 子模块直接修改，需要通过当前仓库工作树或后续上游补丁携带；不能把未带入这些改动的旧 Borealis checkout 当作可复现构建。

## 5. 证据索引

- `docs/global-color-emoji-20261221/global_label_lab_initial.png` — 全局 Label Lab 初始截图
- `docs/global-color-emoji-20261221/global_label_lab_scrolled.png` — 滚动 Label 后续位置
- `docs/global-color-emoji-20261221/presentation_selector_zoom.png` — VS16/文本呈现放大
- `docs/global-color-emoji-20261221/singleline_center_right_zoom.png` — 单行/居中/右对齐放大
- `docs/global-color-emoji-20261221/emoji_lab_runlog.txt` — Lab加载日志
- `docs/global-color-emoji-20261221/fixtures_runlog.txt` — 77项回归日志
- `build-logs/p05-global-emoji-20261221/real/000_start.png` — 正式包真实启动热门页
- `docs/patches/borealis-global-color-emoji-label.patch` — Label tracked diff
- 新泛用模块：`third_party/borealis/library/include/borealis/core/color_emoji_text.hpp`、`third_party/borealis/library/lib/core/color_emoji_text.cpp`
- 新增生成表：`src/core/color_emoji_presentation.hpp`
- Lab：`src/pages/emoji_preview_activity.hpp/.cpp`
