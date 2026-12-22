# 彩色 emoji 弹幕 MVP：Noto Color Emoji sprite 图集 + 混合文字/图片 run（2026-12-21 晚）

> **后续已落地全局 Label：** `docs/kazumi-global-color-emoji-20261221.md`。同一份 atlas 已接入 Borealis `Label`（普通/对齐/截断/换行/滚动动画/原生Button），并在 Eden fixtures 验收页真实截图。最终 release 改为 **`AB4FBA41…`** 33,951,373 B。本文的 `7991A4EF…` 是仅弹幕彩色的上一版中间包；其中“仅弹幕彩色/普通UI单色”的边界已被后续取代，但单码点/复合序列限制仍相同。
>
> **最终复合版：** `docs/kazumi-composite-emoji-20261221.md`，最终包 `D38E54DF…` 38,362,093 B；肤色/国旗/ZWJ/keycap/tag 等多码点正交序列与 Label/弹幕统一解析均已落地。

## 结果

推荐方案已落地为**可运行的彩色弹幕 MVP**：单码点 Unicode emoji 不再只显示单色 Noto Emoji 轮廓，而是在弹幕中显示 **Noto Color Emoji 彩色位图**；中文/普通符号仍由原 CJK 字体绘制。字体/图集都加载失败时仍自动退回此前的单色字体或净化策略。

真实最终包 Eden 截图：`00:13 / 23:40` 暂停，真实网络《学生会也有洞！》第1集，“到此一游”后的 😁 是**黄脸彩色笑脸**（带形状贴合阴影，不再是方框X，也不是单色轮廓）。

![最终彩色 emoji 弹幕特写](color-emoji-20261221/danmaku_color_target_zoom.png)

![最终彩色 emoji 弹幕全图（真实Eden）](color-emoji-20261221/danmaku_color_final_full.png)

## 1. 资源

- 来源：`nimaid-noto-emoji 0.6.1` PyPI wheel 中的 `NotoColorEmoji-Regular.ttf`，name version **2.055**，构建日期标记 `noto-emoji:20260909:...`，SIL OFL-1.1（wheel `OFL.txt` 已附）。
- 没有把25MB的彩色字体直接放进 ROMFS，因为当前 NanoVG fontstash 用 `stb_truetype` 无彩色字形路径；改为在开发机离线抽取其 **SVG 彩色字形**，用 `resvg_py` 逐字渲染为 **48×48 RGBA PNG sprites**。
- 生成产物：
  - `src/resources/emoji_color/noto_color_emoji_48.png`：**2,374,507 B**，1920×1776，40列×37行，每格48×48；
  - `src/resources/emoji_color/noto_color_emoji_48_shadow.png`：**510,558 B**，相同布局的黑色 alpha 轮廓阴影（字形透明度×180/255）；
  - `src/resources/emoji_color/OFL.txt`。
- 图集含 **1442 个单码点 emoji**，从 Noto Color Emoji v2.055 cmap 的符号/非BMP范围筛出且均有可渲染 SVG glyph；0失败、0空图。覆盖此前真实弹幕统计的全部 **23 种非BMP emoji**，包括旧单色字库缺失的 **U+1FAEA**。
- 生成脚本：`build-logs/emoji-color-assets/generate_atlas.py`（lxml + fontTools：抽取目标 `<g id="glyphN">` 及其引用的 defs closure → resvg → Pillow 图集）。
- 证据预览：`docs/color-emoji-20261221/atlas_cell_1f601_preview.png`（从图集取出的 😁 cell 放大）。

## 2. 运行时实现

### 2.1 图集加载

- 新增 `src/view/color_emoji_atlas.hpp/.cpp`：
  - 单例 `ColorEmojiAtlas::load(NVGcontext*)` 用 `nvgCreateImage` 从 romfs 载入两个 PNG（经 stb_image 解码成 RGBA，再上传 deko3d texture）。
  - 校验 `nvgImageSize` 是48的整数倍，保存 color id + shadow id。
- `CMakeLists.txt`：
  - 将 `src/resources/emoji_color` 复制到 `romfs/emoji_color`；
  - `color_emoji_atlas.cpp` 加入应用源列表。
- `main.cpp` 在 Noto mono 字体加载之后：
  - `ColorEmojiAtlas::instance().load(...)` 成功 → `setDanmakuColorEmojiAvailable(true)`；
  - 日志 `Color emoji atlas loaded=1`（最终真实验证与 fixtures 都断言）。
- 本图集是 RGB(A) 彩色 PNG，当前缩放不看 mipmap/pixel format转换；Eden 上可正常显示。

### 2.2 字符可保留规则

`src/core/danmaku_text.cpp` 在简繁转换后的净化现在三态判断：

- 基础 CJK 字体确认可显示的 ± × ← → ↑ ↓ ‖ ▶ ■：始终保留；
- Noto monochrome 字体已覆盖 且 `Emoji font loaded` → 保留并可用单色 fallback；
- Noto Color atlas 覆盖（**1442 codepoints 表 `src/core/color_emoji_table.hpp`**）且 `Color emoji atlas loaded` → 保留给彩色图集绘制；
- 反之，非BMP/高风险符号仍移除（如更旧单色字库没覆盖但彩色图集有的 U+1FAEA 现在**保留成功**）；
- variation selectors/ZWJ/word joiner/bidi/tag/控制字符仍清除，不参与本 MVP shaping。

### 2.3 弹幕混合 run（核心）

`src/view/danmaku_overlay.cpp` 不再把整条 message 直接 `nvgText`：

- UTF-8逐码点判断是否在彩色图集；
- **测量宽度** `measureMessage()`：普通文字连续段用 `nvgTextBounds`，彩色 emoji 每个按 `fontSize × 1.15` 的固定 advance 累加；`ActiveItem.textWidth` 因而同时包含文字与彩色图标，滚动/居中/轨道避让继续正确。
- **绘制** `drawMessage()`：
  - 普通文字 run → `nvgText`（原有 CJK 字体、颜色、offset shadow不变）；
  - 彩色 emoji → `nvgImagePattern` 选 atlas cell。NanoVG 实际签名是 `(cx,cy,w,h,angle,image,alpha)`；offset `cx = px - col*size, cy = py - row*size`，整张 atlas 缩放后以 `(cols*size, rows*size)` 为模式大小，裁在 `[px,py,size,size]` rect 内。实现时已修正最初误用 `ex=ox+width` 导致的透明空框问题。
  - 绘制 size=`fontSize×1.08`，比文字略大以匹配 emoji 视觉高度；间距约 `fontSize×1.15`。
  - 阴影：文字仍用原来的1.5px offset黑色；emoji用同一图集的 alpha silhouette 阴影图偏移1.5px，贴合彩色轮廓。**不使用整块灰色圆角底框**（首次渲染出现灰底，已替换为 silhouette shadow）。
  - opacity/OSD dim 通过 `alphaScale` 乘法传给 image pattern；每 emoji 保留原色，不跟文字 fill 染色。
- fallback：`ColorEmojiAtlas::ready()==false` 时路径完全退回原单色字体/净化，不崩溃。

### 2.4 与单色 fallback 的关系

- 先加载 Noto Emoji Bold 单色 monochrome fallback（上一步 B87E 已有）；
- 彩色 atlas 是第二层可选视觉增强；
- 真正可绘制的 emoji 由 renderer 优先走 atlas；未入 atlas 但单色字体覆盖的（若存在）继续单色；
- 两个都不可用 → 净化删除风险字符。

## 3. 实测

- 最终 release Eden 启动：
  ```text
  15:42:37.175 Emoji font loaded=1
  15:42:37.365 Color emoji atlas loaded=1
  ```
- 真实播放《学生会也有洞！》第1集，真实网络cyfz：`Danmaku loaded ... entries=6935 mode=0`。
- 在 `00:13 / 23:40` 暂停截图：`到此一游😁` 是彩色黄脸笑，颜色、轮廓、阴影正常；同屏中文保持原字体；无方框X、无灰块。证据全图 `docs/color-emoji-20261221/danmaku_color_final_full.png`，特写 `danmaku_color_target_zoom.png`。
- 在此之前同环境同真实评论的单色 Noto fallback 截图为 `docs/emoji-font-fallback-20261221/after_noto_fallback_full.png`。
- 主机单测 **100% passed**（新增 color_emoji table覆盖断言、彩色标志打开后 U+1FAEA/😁保留、复位后删除仍通过）。
- fixtures `build-logs/v0.4/05/20261221-154517-451`：**77 PASS / 0 FAIL / mpv shutdown done / 纹理0**；日志含 `Emoji font loaded=1`、`Color emoji atlas loaded=1`。
- 测试后 AppData 恢复，Eden停止。

## 4. 最终产物

- `build-switch/KazumiNX.nro`：**33,947,277 B**（比单色包31,057,553 B + **2,889,724 B**：彩色atlas2,374,507＋shadow510,558＋OFL许可4,445＋ROMFS/对齐开销）
  - SHA-256 **`7991A4EFE32E18A8F78AE048A6B0134F4074C2328F906E7AEE32D2AD88C90607`**
- `build-switch/KazumiNX-fixtures.nro`：31,702,669 B，SHA-256 `217E7833EA52116EBD36A7875D22E4399AE43865045B4C63A3B76E90193AA445`
- `build-switch/KazumiNX-replay.nro`：33,947,277 B，SHA-256 `A489131B21785EF2C0D657B4718F2D1910C53B314A478F10B165C749DA4A1681`
- MTP仍未连接，未部署。真机需确认 deko3d 两张大图集常驻内存/启动时间/实际画面；Eden已实际通过。

## 5. 本 MVP 的边界（未做部分）

- **仅弹幕彩色**：普通 Borealis Label / 番剧标题 / 设置 UI 中的 emoji 继续由单色 Noto Emoji fallback 显示（这也是上轮建议的分期顺序）。
- **仅单码点 emoji**：图集/查表不做 Unicode emoji sequence shaping；sanitizer 已移除 ZWJ/VS/keycap/控制，因此单码点表情如 😁😂😭💀🐱🦋🔥可以直接彩色。肤色 modifier 目前是独立码点，可能显示为两个并列字形；旗帜/家庭/职业 ZWJ 序列尚未组合成完整单个彩色图案。要做完整需解析 GSUB ligature/emoji-test.txt 最长匹配并准备序列 sprite。
- 图集加载占用约 2×13,639,680=**27,279,360 B** RGBA 纹理内存（GPU/系统实际额度由deko3d分配），尚未做真机长时播放/内存峰值验收；可按实机需要缩减到只保留常用集合、减少 cell 到40/32或去掉 shadow atlas。
- 色彩来自 Noto Color Emoji v2.055 项目 OFL 许可的SVG字形；不是从专有 Windows 字体抽的。图集只 redistribute衍生 PNG，保留 OFL.txt。
- 未做色觉/对比度自动适配；已用暗色 alpha silhouette 阴影提升白亮动画上的可读性。

## 证据文件

- `docs/color-emoji-20261221/danmaku_color_final_full.png` / `danmaku_color_paused_11s.png` / `danmaku_color_target_zoom.png` / `danmaku_color_final_crop.png`
- `docs/color-emoji-20261221/final_runlog.txt`
- `docs/color-emoji-20261221/atlas_cell_1f601_preview.png`
- 源码：`src/resources/emoji_color/*`、`src/core/color_emoji_table.hpp`、`src/view/color_emoji_atlas.*`、`src/view/danmaku_overlay.*`、`src/core/danmaku_text.*`
- 生成脚本和数据：`build-logs/emoji-color-assets/`（wheel、fontTools/resvg依赖、generate_atlas.py、coverage_color.py等）
