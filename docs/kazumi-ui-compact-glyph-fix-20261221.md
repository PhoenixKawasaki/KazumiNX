# 选项紧凑化落地 + 方框X缺字调查/修复（2026-12-21 下午）

> **后续更新（同日下午，已取代本文的“仅清理”最终状态）：** 已进一步集成 wiliwili 自带的 Noto Emoji Bold 单色字库，注册为 `FONT_CHINESE_SIMPLIFIED`/`FONT_REGULAR`/默认字体 fallback。字体成功加载时，覆盖的 emoji **不再删除而是实际显示单色轮廓**（真实第1集截图“到此一游😁”）。字体未加载时自动回退到本文的净化策略。最终包改为 **`54C9BC6F…`**，31,057,553 B。详见 `docs/kazumi-emoji-font-fallback-20261221.md`。本文的 B87E 包/截图是字体集成前的中间版本，保留作调查记录。
>
> **再后续：** 已加入彩色 emoji sprite atlas，最终弹幕单码点 emoji 彩色显示；最终包 **`7991A4EF…`** 33,947,277 B，详见 `docs/kazumi-color-emoji-20261221.md`。54C9是单色中间包。

## 一、正式实施的紧凑样式（除 A4 外全部）

用户确认：“除了 A4 其他全部修正”。最终生产源码已从临时的“统一预览”拆清 A4 例外并正式落地：

### 改动文件

- `src/core/ui_material.hpp`：新增/更新 compact token
  - Row/设置行：`rowPaddingV=10`, `rowPaddingH=16`, `rowMarginBottom=6`, `rowTitleFontSize=17`, `rowSubtitleFontSize=13`, `rowSubtitleGap=2`, `rowChevronFontSize=22`
  - 选项 chip：`chipPaddingV=7`, `chipPaddingH=14`, `chipMarginRight=8`, `chipMarginBottom=6`, `chipRadius=16`, `optionChipFontSize=15`, `iconChipPaddingH=12`
  - **A4 action token 保持原值**：`actionChipPaddingV=10`, `actionChipPaddingH=18`, `actionChipMarginRight=10`, `actionChipMarginBottom=8`, `actionChipRadius=20`, `actionChipFontSize=17`
- `src/core/ui_layout.hpp`：`episodeGridColumns(false)` 4 → **6**。
- `src/pages/detail_activity.cpp`
  - 保留 `makeChipButton`（使用 actionChip tokens，大号原样）专门给 A4：“重新搜索”和“加载更多评论”。
  - 新增 `makeOptionChipButton`（使用 compact chips token）供 A1–A3：播放源规则、线路、选集、分集范围。
  - 播放源规则每行 3 → **5** 个。
  - A4两个调用点没有改成 option helper，继续大胶囊。
- `src/pages/main_activity.cpp`
  - `makeSuggestionChip`/`makeIconSuggestionChip` 使用 compact chip token；历史词、热门词、删除X统一变小。
  - 时间表星期 chip（7个）使用 compact token。
  - `makeRowButton` 使用 compact row token（搜索框/筛选值行/外观选项/清空恢复/导航等全部统一矮）。
  - 热门标签 chip 使用 compact token（小幅收紧）。
  - 其它非选项布局不动；海报/番剧卡/主CTA“加入追番”不动。
- `src/pages/player_settings_activity.cpp`
  - `makeSettingRow` 使用 compact row token，共实际 **12 行**（之前把函数定义也计入成13，本报告修正为12）。
- `tests/test_core.cpp`
  - `episodeGridColumns(false)==6`；
  - 断言新 compact token 与 A4 retained tokens；
  - 增加方框字清理用例；
  - MergeFake 注入“主源独有😁”与纯emoji弹幕，断言保留有效中文、丢弃纯emoji条目且源计数仍正确。

### 正式产物验证截图

![最终生产详情页：已修选项绿框，A4红框豁免](ui-size-audit-20261221/29_final_actual_detail_compact_a4_kept_annotated.png)

- 真实最终生产包在 Eden 运行截图：3线路、11集（6列2行）、14个来源（5列3行）全部紧凑并首屏可见。
- **A4“重新搜索”保持原大号胶囊**，红框单独注明“未缩”。像素检测仍约48px高、宽约138px，与旧版一致。
- 早期预览图12/13之所以A4也变小，是当时临时预览误与选项共用 helper；最终源码已拆开，以29图为准。历史标注文档已加状态说明。
- 其它页的样式预览（14–28图）是同一 token 在临时构建中的真实运行结果；正式源码的 B/C 值与这些 preview 相同，最终真实首页/详情/播放器截图分别见 `docs/glyph-research-20261221/after_ui_trending_full.png`、`after_ui_detail_full.png`、`after_danmaku_full.png`。
- 注意：这批实现只缩小视觉尺寸，尚未外扩透明触摸热区。约36–38px的 chip 视觉高度低于常见44px触摸参考，后续若做触摸验收建议加 wrapper/扩大命中区，不能只凭本轮视觉稿认定触摸已验收。

## 二、方框X（☒/.notdef）调查结论

### 不是“内容编码失败”

排查真实 API 响应、实际渲染截图与代码后，结论是：**文本是合法 UTF-8，没有 U+FFFD 替换字符、没有HTML实体、没有控制字符；失败的是字形覆盖（font missing glyph/.notdef），不是编码解码失败。**

- Borealis Label/NanoVG 只使用选定的 CJK shared font（日志有 `Cannot find custom font romfs:/font/font.ttf`，但中文由平台字体正常显示）；不会对每个缺字自动 fallback 到 emoji/符号字体。
- 字体缺字时 FreeType/NanoVG 画该字体的 `.notdef`：一个空方框内画 X，看起来就是用户说的“方框X”。这与解码失败常见的 U+FFFD � 不同。
- UI 的 `更多 ▸` 中 `▸` 是 U+25B8。真实原包截图 `docs/glyph-research-20261221/before_ui_more_tofu_crop.png` 中“更多”后面就是方框X；同文件正常中文可读，源代码本身为有效UTF-8。`↺` U+21BA 用于“回到热门 ↺”同样不在平台字体覆盖内（同组字符）；`☆` 用于空追番提示，也属于不确定符号，预防性去掉。
- 对比：实际截图确认 `± × ← → ↑ ↓ ▶ ‖ ■` 在 Switch/Eden 中都能显示，所以这些保留。不是“所有非ASCII符号都要删”。

![UI 更多按钮缺字前后](glyph-research-20261221/ui_more_before_after.png)

### 真实弹幕数据里的缺字来源

用之前真实抓取的 Ani API / 中转响应对第1集原文本做统计（Python `scan_danmaku.py`）：

| 源 | 条数 | 含非BMP码点的条数 | 非BMP字符数/种类 | U+FFFD替换符 | 控制字符 | HTML实体 |
|---|---:|---:|---:|---:|---:|---:|
| Animeko `/ani` | 130 | **5**（如 🐱🐱🐱🐱、🦧…、😁、😋、😍） | 19 / 8种 | 0 | 0 | 0 |
| Ani `/dandanplay` 池 | 6716 | **22**（😂💢🤣😭💀🔞🥹等） | 38 / 17种（含1个更新符号U+1FAEA） | 0 | 0 | 0 |
| 中转 chConvert=1 | 2737 | **21** | 37 / 16种 | 0 | 0 | 0 |

- 非BMP emoji 如 U+1F601 😁、U+1F602 😂 超出 BMP，CJK shared font 没有；NanoVG 调 `nvgText` 直接绘整串，没有颜色emoji/符号fallback，于是每个emoji变成方框X。
- 真实现场：原发布包（40656…）第1集从10s续播，13:49真实截图 `docs/glyph-research-20261221/before_danmaku_full.png` 中“到此一游”后出现方框X；对应 Ani 官方真实评论“到此一游😁”（11.09s）。
- 还有 BMP 的 ✊/✌/❤/⚠/☆/□/╯ 等象形符号，以及 combination 的 variation selector U+FE0F、WORD JOINER U+2060；它们可能缺字或变成不可控宽度。

![弹幕缺字前后：真实第1集](glyph-research-20261221/danmaku_tofu_before_after.png)

### 修复内容

1. **UI静态文案**
   - `更多 ▸` → `更多 >`（实际最终包 screenshot: `after_ui_more_safe_crop.png`，方框消失，正常显示大于号）。
   - `回到热门 ↺` → `回到热门`（去掉可能缺字的装饰箭头，不改变动作）。
   - 空追番提示里的 `「☆ 加入追番」` → `「加入追番」`，避免另一个☆可能缺字；主按钮图标本就用 MaterialIcons，仍然正常。
2. **弹幕内容**：新增 `src/core/danmaku_text.hpp/.cpp` → `sanitizeDanmakuText()`
   - 在 `DanmakuSourceRegistry::loadOne` 中 **先 T2S简繁转换，再 sanitize，再继续合并/去重/排序**。
   - 移除：非BMP（emoji、rare CJK ExtB+、tag chars）；U+2300–27BF符号/制表/装饰（保留实测可显示的 ▶ U+25B6、■ U+25A0）；U+2B00–2BFF；私用区；variation selectors FE00–FE0F；零宽/双向控制 200B–200F/202A–202E/2060–206F/BOM；C0/DEL控制。
   - 保留：ASCII、中文、常用全角标点、实测能显示的 `± × ← → ↑ ↓ ▶ ‖ ■` 等；不把有效中文转成问号或乱码。
   - 边缘 trim；若清理后整条为空（如“💀💀”），该条不再显示；否则保留文字并去掉 emoji（“到此一游😁”→“到此一游”）。
   - 真实合并结果条数由 **6888 → 6881**（7条纯符号/emoji-only条目消失）；其余含emoji评论保留可读文字。
3. **实测验证**
   - 最终生产包真实播放第1集约10s：`final_runlog` 显示 `Danmaku loaded source=合并·弹弹play中转+Animeko entries=6881 mode=0`；截图同一位置“到此一游”后已无方框X（`docs/glyph-research-20261221/after_danmaku_full.png` / `after_danmaku_clean_crop.png`）。
   - UI最终包真实 `热门番组` 截图：`更多 >` 正常，紧凑标签生效（`after_ui_trending_full.png`）。
   - host单测：`100% tests passed`（包含 sanitize 真实样本、纯emoji条目丢弃、merge后中文保留、T2S及DM84旧测试）。
   - fixtures：`build-logs/v0.4/05/20261221-143138-781`，**77 PASS / 0 FAIL / mpv shutdown done / 纹理0**。

### 残留边界

- 本修复是“对单CJK字体可确定缺字范围做客户端清理”，不是给Switch增加emoji字体；被删掉的emoji不会显示为图片，只保留文字。
- 仍可能有个别BMP生僻字/特殊组合字符缺字，因为无法从仓库读出Switch shared font cmap 做每码点查询；已在真实样本覆盖 emoji、变体选择符、零宽字符等主要来源。动态番剧标题/制作人员中的极少数生僻字不在弹幕清理范围内。
- 若要完整显示emoji，需要内置兼容的monochrome符号字体并给NanoVG加per-glyph fallback/颜色emoji支持，工作量更大，本轮未做。
- 资料与证据：`docs/glyph-research-20261221/`（before/after全图、放大裁剪、UI对比板、弹幕对比板、before日志）；扫描脚本在 `build-logs/ui-size-audit-20261221/scan_danmaku.py`；T2S表含rare扩展映射，sanitize在其后防止它再产缺字。

## 三、最终产物与部署状态

- `build-switch/KazumiNX.nro`：**30,175,453 B**
  - SHA-256 **`B87E452AFF20DE182C22BAAE34372A6A2DDC6922B11B0C4984E9CA3A9C27A475`**
- `build-switch/KazumiNX-fixtures.nro`：27,930,845 B，SHA-256 `65F956A61105DB4BD264730DCD087814BAFD680AD8B023DA499949FA63CC517C`
- `build-switch/KazumiNX-replay.nro`：30,175,453 B，SHA-256 `D4B1F37196F02F8B62BBEF6B408C1509C21CA968D946475F37053C96A462A2DA`
- 说明：视觉截图在14:24–14:25用的最终功能构建 hash `F8B6CAE8…`；之后仅把 `Player settings opened typography=...` 诊断日志恢复为原 typography token 输出（fixtures测试脚本要求），**无UI/行为差异**，最终重编为 `B87E452A…` 并跑过主机单测、fixtures、最终真实包截图对应的代码状态。最终源码已恢复全部预览改动，仅留下正式紧凑/清理改动。
- `build-switch/KazumiNX.nro` 的 MTP 部署：14:36检查 `Shell.NameSpace(17)` 仍只有本机 C:/D:，**未连接、未部署**。连接后运行 `scripts/deploy_mtp.ps1` 并读回 SHA。真机仍需复测：紧凑UI触摸热区、弹幕无方框实际显示、原P0/P1回归。
- 测试后 AppData 已恢复备份，Eden进程已停止。
