# 用字库 fallback 解决缺字：Noto Emoji 落地 + wiliwili 对照检查（2026-12-21 下午）

> **后续最终状态：** 全局 UI `Label` 也已接入彩色 emoji（单色 Noto Emoji 仍作为文本默认呈现/活动光标/复合序列的 fallback）。最终 release `AB4FBA41…` 33,951,373 B；详见 `docs/kazumi-global-color-emoji-20261221.md`。本文的 `54C9BC6F…` 是单色阶段中间包。
>
> 复合序列现已支持，最终 release `D38E54DF…` 38,362,093 B，详见 `docs/kazumi-composite-emoji-20261221.md`。

> **后续状态：** 已继续落地彩色 emoji 弹幕 MVP（Noto Color Emoji v2.055 SVG→48px RGBA sprite atlas + 混合文字/图片 run）。最终包为 `7991A4EF…` 33,947,277 B，真实第1集“到此一游😁”现在显示彩色黄脸。单色 Noto Emoji 仍是 fallback 与普通 UI 的显示字体。详见 `docs/kazumi-color-emoji-20261221.md`。本文的54C9包/截图是彩色集成前的中间版本。

## 1. 结论

- **可以解决，已落地并真实运行验证。** 使用 wiliwili 已内置的 **Noto Emoji Bold v2.001**（单色轮廓字库，**877,472 B**，OFL-1.1）作为 NanoVG fallback。
- 真实验证：原包“到此一游 + U+1F601”显示成“到此一游 + 方框X”；最终包同一评论显示成 **“到此一游 + 单色笑脸”**，emoji 不再删除也不再是方框。
- **wiliwili 已经专门处理了这个问题**：它自带同一份 `resources/font/emoji.ttf` 并在初始化前设置 `USER_EMOJI_PATH`；它通常不会出现我们原包这种常见 emoji 方框。但并非对任何 Unicode 符号都免疫：其 v2.001 字库不覆盖 U+1FAEA 这种更新码点，也不覆盖 `▸ ↺ ╯ □` 等非 emoji 符号。详见第 5 节。

![原包方框X → Noto Emoji fallback 单色笑脸（真实番剧第1集）](emoji-font-fallback-20261221/tofu_to_noto_fallback_before_after.png)

## 2. 字体来源与许可

- 复用文件：`reference/wiliwili/resources/font/emoji.ttf`
- 复制到：`src/resources/font/emoji.ttf`
- 大小：**877,472 B**
- SHA-256：`11B9D9B7C8782DC974C89A0E2A65E51759DF70FE6166FEE7E1C110D74C8191C8`
- 与 wiliwili 原文件哈希一致（同一个 binary，没有修改字形/子集）。
- name 表：`Noto Emoji` / `Bold` / `Version 2.001` / `NotoEmoji-Bold`，Copyright 2013, 2022 Google Inc.；name 13 明确写 SIL Open Font License Version 1.1。
- 新附带许可：`src/resources/font/emoji-LICENSE.txt`（Noto 版权声明 + OFL 1.1 全文）；构建也把 `font/emoji.ttf` 与 `emoji-LICENSE.txt` 写入 romfs。
- 参考 wiliwili revision `88e5876`。wiliwili 整体是 GPLv3，但字体文件本身按其 name 表与仓库 `resources/font/LICENSE.txt` 是 OFL-1.1；仅复用字体资源并保留许可。

## 3. 实现

### 3.1 ROMFS 与权限

- `CMakeLists.txt` 的 `KAZUMI_ROMFS_ASSETS` 新增：
  `copy_directory src/resources/font -> romfs/font`
- 资产：`romfs:/font/emoji.ttf`、`romfs:/font/emoji-LICENSE.txt`。

### 3.2 启动时加载并注册 fallback

`src/main.cpp`：在 `Application::init()`/`createWindow()` 后 Material Icons 加载处紧邻：

```cpp
bool emojiFontLoaded = brls::Application::loadFontFromFile(
    brls::FONT_EMOJI, "romfs:/font/emoji.ttf");
if (emojiFontLoaded) {
    // nvgAddFallbackFontId for:
    //   FONT_CHINESE_SIMPLIFIED  ← danmaku overlay explicitly uses this font
    //   FONT_REGULAR             ← ordinary UI Labels
    //   Application::getDefaultFont() (若为不同ID)
    kazumi::setDanmakuEmojiFontAvailable(true);
}
brls::Logger::info("Emoji font loaded={}", emojiFontLoaded ? 1 : 0);
```

为什么需要显式注册：Borealis 的 `USER_EMOJI_PATH` 为空；桌面 loader 仅把 emoji fallback 加到 `FONT_REGULAR`，而弹幕 `DanmakuOverlay` 显式设置了 `FONT_CHINESE_SIMPLIFIED`。现在 Switch 与 Eden 都在同一处加入 fallback 链，不依赖平台默认是否相同。

真实日志：

```text
14:54:34.184[INFO] Material Icons font loaded=1
14:54:34.185[INFO] Emoji font loaded=1
```

`scripts/test_eden.ps1` 的 fixtures 回归新增 `Emoji font loaded=1` 断言。

### 3.3 字符覆盖表与 sanitizer 调整

- 新增 `src/core/emoji_glyph_coverage.hpp`：由 Noto Emoji Bold cmap 生成的 162 个连续区段（1488 个有效码点，其中 1300 个非BMP）。`emoji_coverage::covers(cp)` 二分查询。生成脚本保存在 `build-logs/glyph-research-20261221/generate_emoji_coverage.py`。
- `src/core/danmaku_text.hpp/.cpp` 新增 `setDanmakuEmojiFontAvailable(bool)`：
  - **字体未加载（flag=false）**：保持上一版安全降级，删 emoji、pictograph 等风险字符；
  - **字体已加载（flag=true）**：
    - Noto cmap 覆盖的 emoji/符号保留（😁😂🤣😭💀🐱✊✋❤⚠…）。
    - 始终移除无 shaping 支持/不可见控制：variation selector U+FE00–FE0F、ZWJ U+200D、WORD JOINER U+2060、keycap 组合 U+20E3、tag、bidi、C0/DEL、私用区。
    - 实测字体支持的普通基础符号 ± × ← → ↑ ↓ ‖ ▶ ■ 保留。
    - Noto 2.001 不覆盖的 U+1FAEA、▸、↺、╯、□、罕见 CJK Ext B 等仍移除，不重新产出方框。
- `DanmakuSourceRegistry::loadOne` 仍是：T2S简繁转换 → sanitize（按 fontAvailable 决定保留/删除）→ 合并去重排序。

### 3.4 实测结果

- 最终 release 启动日志有 `Emoji font loaded=1`。
- 真《学生会也有洞！》第1集，真实网络 cyfz 视频，最终包合并弹幕 `entries=6934 mode=0`。这个数字与更早的6881/6888不是同一时刻快照（上游池在此期间有新增/变化），只用于证明最终本次真实加载成功。
- 真实视频暂停在 `00:13 / 23:40` 的 Eden 截图里，“到此一游”后可见 Noto 单色笑脸轮廓（zoom：`docs/emoji-font-fallback-20261221/after_noto_fallback_crop.png`；全图：`after_noto_fallback_full.png`）。
- 同一处原包（无字库）为 .notdef 方框X（证据：`docs/glyph-research-20261221/before_danmaku_full.png` / `before_danmaku_tofu_crop.png`）。
- 结果为**单色**微笑轮廓，颜色随文字fill（不是彩色 emoji 原图）；不再删除该 emoji。

## 4. 测试与最终产物

- 主机单测：**100% passed**。
  - 默认 flag=false 的旧净化断言仍通过；
  - flag=true：😁/💀/🥚🐣😇 保留；✋✊❤ 保留并去 VS16；U+1FAEA、𠀀、▸↺□╯ 丢；flag 复位后恢复删除。
- fixtures：`build-logs/v0.4/05/20261221-145944-793`  
  **77 PASS / 0 FAIL / mpv shutdown done / 纹理0**，日志含 `Emoji font loaded=1`。
- 最终产物：
  - `build-switch/KazumiNX.nro`：**31,057,553 B**，SHA-256 **`54C9BC6FB21F6E785FB15122B0E34B3C98C05E88FED7D60DCF166B53D62A8F34`**
    - 相比上一包30,175,453 B，增加 **882,100 B**（字体877,472＋许可4,468＋ROMFS/打包开销）。
  - `build-switch/KazumiNX-fixtures.nro`：28,812,945 B，SHA-256 `101A071C28CC2D6341F6A664267B1ABCF2F523833C03A817449652352295DF85`
  - `build-switch/KazumiNX-replay.nro`：31,057,553 B，SHA-256 `1975DF47B101450A9B8C2377BEA3608CAD00261FD371B048642E725B93ACB09F`
- MTP 未连接，本包尚未部署。真机仍需确认 SharedFont 环境下的实际 emoji 渲染/大小/性能；Eden 桌面用 msyh/regular + Noto fallback已实际通过。

## 5. wiliwili 项目是否也有同样问题（静态检查）

检查对象：`reference/wiliwili` revision `88e5876`。

### 已有的解决

1. wiliwili **已内置** `resources/font/emoji.ttf`，877,472 B，Noto Emoji Bold v2.001，SHA 同上。
2. `wiliwili/source/utils/config_helper.cpp:1097-1101`
   ```cpp
   brls::FontLoader::USER_EMOJI_PATH = getConfigDir() + "/emoji.ttf";
   if (access(...) == -1) USER_EMOJI_PATH = BRLS_ASSET("font/emoji.ttf");
   ```
   支持用户放自己的emoji.ttf，否则用内置。
3. `ProgramConfig::instance().init()` 在 `main.cpp` 的 `Application::init()` **之前**调用，所以路径在字体加载时已生效。其项目规范的 `library/borealis` 在参考树里是空子模块，无法直接读它的 switch_font.cpp；但该 fork 与我们的 Borealis 同为 brls，`USER_EMOJI_PATH`/`FONT_EMOJI` hook 是 wiliwili 自己配置的，说明它专门加入这个能力。
4. wiliwili 的弹幕若使用自定义 `danmaku.ttf`，还会 `nvgAddFallbackFontId(danmakuFontId, Application::getDefaultFont())`，避免自定义弹幕字体漏中文。

### wiliwili 实际覆盖检查

用 fontTools 读取其 emoji.ttf 的 cmap：

- 共 **1488 个有效映射**（189 BMP + 1300 非BMP）；
- wiliwili UI 里真实写的表情 `👍 😀 🎉 ❤️ 🚀 👀 🤐` 全部覆盖；
- 我们本次真实弹幕数据中出现的 **23 种不同非BMP emoji，其字体覆盖22种**；
- 唯一没覆盖的是 **U+1FAEA**（2条真实弹幕出现）。该字符比 Noto Emoji v2.001 新，wiliwili 若收到同样评论仍可能落到 `.notdef` 方框X，除非系统有其他更新的 fallback。
- wiliwili 我们抓到的真实样本中还有 `□` `╯` `▸` `↺` 等；**Noto emoji.ttf 不覆盖这些**（cmap 查询均为 no）。其系统 CJK 字体对其中部分是否覆盖取决于平台；这是非 emoji 符号风险，不能由 emoji.ttf 单独保证。
- wiliwili 的 `video_comment.cpp` 另对 Bilibili 官方图片表情用 RichTextImage（30/50px）显示，与 Unicode emoji 是两套路径；这部分它也有处理。

### 对 wiliwili 的结论

**wiliwili 已经针对“常见 Unicode emoji 缺字”做了较充分处理，不属于原封不动的原问题状态。** 它自带 Noto Emoji fallback，绝大多数常见 emoji 不会方框。但它不是“所有符号都免疫”：较新的 U+1FAEA、Noto 未含的装饰符号/生僻CJK仍可能缺字；且本轮未编译运行 wiliwili，只做源码+字体cmap静态核查。

我们的方案复用它的字体，但在其基础上多了：显式注册到中文主字体（覆盖 danmaku/桌面差异）、按 cmap 精确判断是否保留、字体未加载时自动降级净化，避免“字体缺这个新emoji又变成方框”。

## 6. 证据文件

- `docs/emoji-font-fallback-20261221/tofu_to_noto_fallback_before_after.png`（本报告顶部）
- `docs/emoji-font-fallback-20261221/after_noto_fallback_full.png`（最终包真实Eden全图）
- `docs/emoji-font-fallback-20261221/after_noto_fallback_crop.png`（笑脸特写）
- `docs/emoji-font-fallback-20261221/final_runlog.txt`（Emoji font loaded=1、entries=6934）
- `docs/glyph-research-20261221/before_danmaku_full.png`、`before_danmaku_tofu_crop.png`（原包方框X）
- `build-logs/glyph-research-20261221/inspect_emoji_font.py`、`generate_emoji_coverage.py`、`scan_wiliwili_symbols.py`
- 字体/许可：`src/resources/font/emoji.ttf`、`src/resources/font/emoji-LICENSE.txt`
