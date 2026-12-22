# 复合彩色 emoji 补完整：肤色/国旗/ZWJ/keycap/tag 序列 + Label/弹幕共用解析（2026-12-21 傍晚）

## 0. 结论

**上一轮列出的最大缺口——“只有单码点彩色”——已经补上。** 现在全应用 `brls::Label` 和 `DanmakuOverlay` 都会把 Noto Color Emoji 的规范复合序列作为一个完整彩色单元匹配、测量、绘制、截断/换行：

- 肤色：`✋🏽 👍🏽 ✊🏿`
- 国旗：`🇨🇳 🇯🇵`
- ZWJ 职业/家庭/彩虹/燃烧心：`👩‍💻 👨‍👩‍👧‍👦 🏳️‍🌈 ❤️‍🔥`
- Keycap：`1️⃣ 2️⃣`，以及省略 VS16 的等价输入
- tag 序列国旗：`🏴󠁧󠁢󠁥󠁮󠁧󠁿`（England）

最终 release：**38,362,093 B**，SHA-256 **`D38E54DF1929FBD2EBC7FEA380BD82FAF8607C5531DA8B0D1B3E37D61A1DA30E`**。Eden 模拟器 host/fixtures/直接弹幕/全局 Label 验收通过；MTP 未连接，真机未部署。

![Label 复合 emoji 验收](composite-emoji-20261221/label_composites_zoom.png)

![DanmakuOverlay 复合 emoji 验收](composite-emoji-20261221/danmaku_composites_zoom.png)

## 1. 资源扩展

### 1.1 从 Noto GSUB 生成规范复合序列

数据源仍是同一份 `nimaid-noto-emoji 0.6.1` wheel 的 **NotoColorEmoji-Regular.ttf v2.055**（OFL-1.1）；未引入其它字体/图片授权。

开发机脚本 `build-logs/emoji-color-assets/generate_full_atlas.py`：

1. 反转 `cmap` 得到 glyph name → codepoint；反转 GSUB 的 2564 条 ligature rule 得到 glyph 序列 → 目标 glyph。
2. 与 `emoji.EMOJI_DATA` 中 **status=2 的完全限定多码点 emoji** 交叉检查：
   - **2563 条规范复合序列全部被 Noto GSUB 覆盖**，无遗漏；
   - GSUB 另有 1 条 tag-cancel 非规范组合不收录。
3. 用原有 lxml 抽取目标 `<g id="glyphN">` + defs closure → resvg 光栅化的方式绘制目标 glyph。

### 1.2 新 atlas

- `src/resources/emoji_color/noto_color_emoji_48.png`
  - **3072×3024**，RGBA，64列×63行，每格48×48，共4032槽；
  - 实际使用 **3984 个 glyph cell**；
  - PNG **5,994,550 B**。
- `src/resources/emoji_color/noto_color_emoji_shadow_24.png`
  - **1536×1512**，每格24×24的黑色 alpha silhouette；
  - 由彩色图集逐格 LANCZOS 缩至半分辨率，避免原版整张缩放跨 cell 渗色；只用于弹幕柔和阴影；
  - PNG **729,166 B**。
- `src/resources/emoji_color/OFL.txt` 仍保留。

**为什么不是 4005 个新 cell：** 1442 个单码点映射 + 2563 个序列映射 = **4005 条规则**；其中21条序列（11个keycap、10个国旗）的 GSUB 目标 glyph 和旧单码点表里的兼容/PUA码点共享同一个glyph，直接复用旧 cell。因此新增独立glyph仅2542个，总使用1442+2542=**3984** cell，atlas中另有48个未用透明槽。

### 1.3 生成的元数据

- `src/core/color_emoji_table.hpp`：原1442单码点顺序保持，仅 `kColumns` 从40改为64。
- `src/core/color_emoji_sequences.hpp`（约138KB源表）：
  - `kMaxSequenceLength = 9`；
  - `kSequenceCount = 2563`；
  - `kSequenceCodepoints[]`：去掉 VS16/VS15 后的归一化序列扁平数组；
  - `kSequenceLengths[]` / `kSequenceAtlasIndex[]`：max9、绝对atlas cell index。
- `src/core/color_emoji_presentation.hpp`：仍由原1442单码点的 `Emoji_Presentation` 生成，未改。

## 2. 运行时最长序列匹配

### 2.1 Borealis `ColorEmojiText`

`third_party/borealis/library/include/borealis/core/color_emoji_text.hpp/.cpp`：

- 新增 `setSequences(codepoints,lengths,atlasIndices,count)`，启动时构造只读前缀 trie（按首码点排序二分）。
- `nextUnit()` 顺序变更：
  1. 若注册了序列且 atlas ready，先从当前位置扫描最多9个归一化码点，跳过 VS16/VS15 并记录真实字节终点；
  2. trie 最长前缀匹配；尾随 VS16 计入消费长度；
  3. 命中 → 返回一个 `color=true,index=<绝对cell>` 的 unit，整个序列只占一个 emoji advance；
  4. 遇到 VS15 则取消此次彩色匹配（尊重文本呈现）；
  5. 未命中 → 走原有单码点+默认呈现逻辑；
  6. 单码点也没有 → 普通文字。
- `measureLine/drawLine/wrapLines` 无需另写分支：它们本来就在 unit 粒度工作，因此序列自动是一个原子单元，折行不会被拆开，截断边界不会切一半。
- 普通 Label 仍只在 text 实际含彩色 unit 时走混合路径。

### 2.2 应用注册

`src/view/color_emoji_atlas.cpp`：

- 加载并校验新的 3072×3024彩色图集；
- 加载并校验 1536×1512、cell24 的 shadow；
- `setAtlas(...)` 后立即 `setSequences(kSequenceCodepoints,kSequenceLengths,kSequenceAtlasIndex,...)`。
- 新增 getter `shadowWidth/shadowHeight/shadowCellSize`，供弹幕按24px源cell绘制半分辨率影子。

### 2.3 DanmakuOverlay 统一到同一解析器

`src/view/danmaku_overlay.cpp` 删除了自己那份 `decodeOne + color_emoji::indexOf(raw cp)` 单码点查表，改为直接使用 `brls::ColorEmojiText::nextUnit()`：

- 测量：普通 run 用 `nvgTextBounds` 的逻辑 advance，彩色 unit 一律 `fontSize*1.15`；
- 绘制：普通 run 原字体，彩色 unit 用返回的绝对 `index` 绘制；彩色/阴影 cell 都支持新64列布局；
- 半分辨率 shadow atlas 上采样到同一 sprite 矩形，偏移1.5px，保持弹幕可读性；
- **Danmaku 与 Label 现在共享同一套 VS16/VS15和最长序列规则，不再出现 Label 尊重文字呈现而弹幕 raw 强制彩色的分歧。**

### 2.4 sanitizer：只在字体/图集可用时保留合法序列

`src/core/danmaku_text.cpp`：

- 当 `Color emoji atlas` 可用（`setDanmakuColorEmojiAvailable(true)`）时，字符串每个位置先尝试与Borealis相同的规范化trie最长匹配；命中则原样保留整段字节，即使其中有 ZWJ U+200D、VS16 U+FE0F、keycap U+20E3、tag U+E00xx 等。
- 单码点：atlas 内默认彩色字符无VS也彩色；默认文字字符无VS保持普通文本；VS16保留并由通用解析器判为彩色，VS15保留并判为文本。普通字体与单色 Noto fallback 继续覆盖不支持的文本呈现。
- 未命中任何合法序列的孤立 ZWJ/VS/word joiner/tag/bidi/PUA/C0仍按旧安全规则删除，不能漏进渲染。
- 彩色 atlas 不可用时完整保留旧的“删除风险符号”降级行为；host测试仍覆盖 color=false→emoji删除。
- 纯文字/中英文/RTL控制处理不变；T2S仍先于sanitize。当前抓取的真实弹幕池里没有发现复合序列，因此新增序列渲染用确定的fixture输入验证，而不是靠碰运气找真实评论。

## 3. Eden 模拟器验证

### 3.1 全局 Label（真实 `brls::Label`）

`EmojiPreviewActivity` 增加“4b 复合 emoji”行，并让截断行/自动换行行包含家庭、国旗、职业、彩虹等序列。最终 fixtures 的截图 `docs/composite-emoji-20261221/global_label_composites_final.png` 显示：

- 肤色手势是指定肤色的单个手势（不是基础手+色块）；
- 🇨🇳🇯🇵 是完整国旗；
- 1️⃣2️⃣ 是完整蓝色键帽；
- 👩‍💻 / 👨‍👩‍👧‍👦 / 🏳️‍🌈 / ❤️‍🔥 是对应单个彩色图案；
- 🏴󠁧󠁢󠁥󠁮󠁧󠁿 是完整英格兰tag国旗；
- 截断 Label 中 `家庭👨‍👩‍👧‍👦 国旗🇨🇳 到此一游😁` 均完整绘制，最终省略号位置正常；
- 自动换行行中复合图案整体随行宽度折到下一行，未拆成组件；增长后最终自动显示4行，未压到按钮/下一条。
- 其余单行/居中/右对齐/呈现选择/滚动/原生Button也仍全部通过。

### 3.2 直接 DanmakuOverlay

新增 fixtures-only `DanmakuEmojiPreviewActivity`（marker 内容为 `danmaku`）：自定义 `brls::View` 绘制深蓝底并调用真正的 `DanmakuOverlay::draw`，传5条合成彩色弹幕（顶部固定type=5、`speedScale=0.05`使其在截图时仍存活；首帧先draw t=0建立cursor），不依赖网络/视频时间点。

最终截图 `docs/composite-emoji-20261221/danmaku_composites_final.png` 显示：

- 白色/黄色/青色/绿色不同文字色正常；
- 复合 emoji 与原色保持彩色、不被文字颜色染色，半分辨率 silhouette shadow可见且无灰块；
- `© 文本；©️ 彩色；❤ 文本；❤️ 彩色` 在弹幕路径也与Label统一；
- 关闭/重载背景后实际绘制正常，无崩溃/terminate。

### 3.3 自动回归

- 主机单测：**100% passed**。
  - 增补 `kSequenceCount==2563`、maxlen9、肤色/国旗/keycap/职业/彩虹/燃烧心/tag序列查找、索引范围<3984；
  - sanitizer测试：肤色、国旗、👨‍👩‍👧‍👦、👩‍💻、🏳️‍🌈、❤️‍🔥、1️⃣/1⃣、England tag全部原样保留；©/©️/❤/❤️/✋🏾选择正确；孤立ZWJ/wordjoiner/VS仍删除。
- fixtures 最终包：`build-logs/v0.4/05/20261221-171822-821`
  - **77 PASS / 0 FAIL / mpv shutdown done / 纹理0**；
  - 最终fixtures包hash与run目录sha256一致：`88176569D2D923E1280D6274D6F27C1AEDCC3B1BD365C52C72E28A95DECC6145`。
- 最终正式 release 在 Eden 启动：`Emoji font loaded=1`、`Color emoji atlas loaded=1`、`MainActivity pushed`；无terminate/unknown exception。普通热门/时间表 UI 正常。**最终包本轮未重新走完真实视频播放器网络流程**；直接DanmakuOverlay验收与上一版真实视频回归提供渲染/路径证据。
- 测试后停止Eden、清除全部start marker、还原AppData备份。

## 4. 最终产物

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,362,093 B** | **`D38E54DF1929FBD2EBC7FEA380BD82FAF8607C5531DA8B0D1B3E37D61A1DA30E`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,125,677 B | `88176569D2D923E1280D6274D6F27C1AEDCC3B1BD365C52C72E28A95DECC6145` |
| `build-switch/KazumiNX-replay.nro` | 38,370,285 B | `7FE23347FA67794E8854C78115CDC91DC682C1E063B207A39D5623074CD00FEA` |

相比全局Label初版 `AB4FBA41…` 33,951,373 B：正式包 + **4,410,720 B**（新atlas/hash等资源约 +3.84MB、代码/布局等其余开销）。
GPU RGBA纹理估算：彩色 3072×3024×4=**37,158,912 B**；shadow 1536×1512×4=**9,289,728 B**；合计 **46,448,640 B ≈44.3 MiB**（上一版27,279,360 B ≈26.0 MiB，增加约18.3 MiB）。另有CPU临时解码/PNG缓存。**真Switch内存/启动时间仍未验收**；当前宽高均<4096，选64列是为了避免1920×4848的高超过常见4096纹理上限。

## 5. 仍未落地的边界

- 复合序列范围是 **Noto Color Emoji v2.055 GSUB + emoji库status2完全限定多码点**：2563规范序列全部覆盖；status3 minimally-qualified/status4 unqualified由运行时忽略VS16归一化匹配，不需要重复cell。字体未收录的未来emoji仍只能单色/文字或移除。
- 字体GSUB整形并没有整体接入NanoVG；我们是**用GSUB作为离线地图，运行时查Trie+最长匹配**。因此不实现Noto GSUB支持的书写系统复杂整形（阿拉伯/印度文等不属于emoji范围）。
- 可编辑活动光标Label仍走旧单色，当前KazumiNX无此控件。
- mpv字幕/OSD等自有文本仍未接入；只覆盖应用Label与弹幕。
- 真机deko3d 3072×3024 RGBA纹理能否加载、内存峰值/帧耗时仍待部署验证；本轮只验证Eden宿主渲染路径。

## 6. 证据索引

- `docs/composite-emoji-20261221/global_label_composites_final.png` — 最终fixtures全局Label页
- `docs/composite-emoji-20261221/label_composites_zoom.png` — 复合Label行放大
- `docs/composite-emoji-20261221/danmaku_composites_final.png` — 直接DanmakuOverlay合成验收
- `docs/composite-emoji-20261221/danmaku_composites_zoom.png` — 弹幕行放大
- `docs/composite-emoji-20261221/label_lab_runlog.txt`、`danmaku_lab_runlog.txt`、`fixtures_final_runlog.txt`
- 生成脚本：`build-logs/emoji-color-assets/generate_full_atlas.py`、`analyze_gsub_map.py`、`generate_presentation.py`
- 源资源：`src/resources/emoji_color/noto_color_emoji_48.png`、`noto_color_emoji_shadow_24.png`、`OFL.txt`
- 元数据：`src/core/color_emoji_table.hpp`、`color_emoji_sequences.hpp`、`color_emoji_presentation.hpp`
- 运行时代码：`third_party/borealis/library/lib/core/color_emoji_text.cpp`、`src/view/color_emoji_atlas.cpp`、`src/view/danmaku_overlay.cpp`、`src/core/danmaku_text.cpp`
- Lab：`src/pages/emoji_preview_activity.hpp/.cpp`
