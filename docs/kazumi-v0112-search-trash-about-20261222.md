# KazumiNX v0.11.2：逐条×历史、等高观看历史垃圾桶、贡献者署名与关于GPL弹窗

## 1. 最终交互与视觉

### 搜索记录：恢复紧凑 ×，逐条删除

- 每条搜索记录一行：`[搜索词chip][×chip]`。
- × 使用 Material Icons `kClose`，不是垃圾桶；中性 secondary 灰色、同 `surfaceRaised` 背景，不做红色警示块。
- × 与左侧历史词 chip **同字号（optionChipFontSize=15）、同垂直padding（7）、同字体行高**，不再用固定大高度，自然等高；图标按钮宽度按图标+左右padding12自然形成近方chip。
- 每条独立确认：“删除搜索记录「词」？”，确认后仅删该条；调用`removeSearchHistory`、重绘剩余记录。下一焦点优先落到剩余列表首条×；没有剩余时回搜索框。状态行显示“已删除搜索记录「词」”。
- D-pad：聚焦历史词按→可真实选中右侧×，按←返回搜索词；A打开确认，取消/确认均工作。保留底部“清空搜索记录”统一入口。

### 追番与观看历史

- **追番卡片移除了全部垃圾桶**：恢复为干净、整张可点进详情的海报卡和原网格。仍保留`removeFavorite`存储API及其单测作为数据层能力，但0.11.2 UI不再暴露该操作。
- **唯有观看历史**保留垃圾桶在卡片右侧：独立兄弟控件，不覆盖卡片，不误触详情。
- 垃圾桶最终宽度 **56px**，高度 **114px**，与左侧观看历史卡显式高度**完全相同**；不再用44或66方形块，不抢卡片视觉。
- 栏背景/描边=surfaceRaised中性同卡片，图标仍33px（初始22px的1.5x）使用柔和error色；既清楚可辨又不做成整套红色告警。卡片保持原填充/内边距、封面、标题、看到集数、chevron、margin；只显式固定高度114与其右侧动作对齐。
- D-pad从观看历史卡→选中垃圾桶，←可回到卡；A弹确认“删除「名称」的观看记录？该条目的本地播放进度也会清除。”确认后仅删除该条历史及resume，追番仍在且其卡片无删除按钮。删后重建当前页更新计数/空态，焦点优先下一个观看历史垃圾桶；没有历史时回追番海报卡或侧栏。搜索历史不受影响。
- 无页尾批量清空，无追番/历史批量按钮。

### 作者与“关于 KazumiNX”

- 作者统一为 **`Kazumi contributors / Animeko contributors / PhoenixKawasaki`**：
  - `CMakeLists.txt: KAZUMI_AUTHOR`，写入NACP；
  - README与版本元数据；
  - `scripts/deploy_mtp.ps1`从CMake读取作者并输出，不再硬编码旧名；文件以UTF-8 BOM保存以兼容Windows PowerShell5.1。
- “我的”页末“关于 KazumiNX”整行可聚焦（原先不可选中）；有副标题和chevron，焦点描边清晰；A或轻触打开弹窗。
- 弹窗标题“关于 KazumiNX”，显示作者与版本0.11.2：
  - **源项目 · Kazumi**：https://github.com/Predidit/Kazumi （本地Kazumi源仓库remote复核）
  - **参考项目 · Animeko**：https://github.com/open-ani/ani （本地Animeko参考源码README/gradle确认，仓库名为open-ani/ani）
  - **参考项目 · wiliwili**：https://github.com/xfangfang/wiliwili （本地wiliwili源仓库remote/README确认）
- 同时显示 **Kazumi 开源使用协议 · GNU General Public License v3.0** 并直接加载完整许可证原文，而不只写名称：
  - 原文取自`reference/Kazumi/LICENSE`，35,823字节，SHA-256 `230184F60BAE2FEAF244F10A8BAC053C8FF33A183BCC365B4D8B876D2B7F4809`（GPLv3）；
  - 原样加到`src/resources/licenses/Kazumi-GPL-3.0.txt`，CMake ROMFS每次构建清理旧licenses并复制到`romfs:/licenses/`；
  - 运行时从该资源读取完整GPLv3文本；若资源不可读才退回到名称/版本/源链接摘要；
  - 弹窗内容位于500px高`ScrollingFrame`（NATURAL），下方“关闭”按钮默认焦点；B也能关闭，关闭后焦点返回“关于 KazumiNX”行。截图可见开头正文。

## 2. 最终实拍与验证

- `docs/simple-search-trash-20261222/v0.11.2_search_history_dark.webp`：逐条删除“保留记录”之后，只剩“日常”及其紧邻的紧凑×；两者可见高度相同，×是灰色轻量chip并带焦点框；状态行“已删除搜索记录「保留记录」”。搜索框→结果→搜索记录→清空记录的布局保持。
- `docs/simple-search-trash-20261222/v0.11.2_history_trash_dark.webp`：追番(1)上方只有干净海报卡，无垃圾桶；最近观看历史(1)卡片右侧是独立、与其等高114px的中性窄栏垃圾桶；筒图标33px清楚但不刺眼。
- `docs/simple-search-trash-20261222/v0.11.2_about_popup_gpl.webp`：实际点开“关于 KazumiNX”的弹窗。作者/版本、源项目Kazumi/参考项目Animeko与wiliwili的完整地址、GPLv3标题与开头许可证正文可见；“关闭”按钮在底部。
- `docs/simple-search-trash-20261222/v0.11.2_fixture_all_checks_pass.webp`：最终绿色**REPLAY COMPLETE - ALL CHECKS PASS**，焦点回到已选中的About行。

### 最终Fixture回归

- 搜索简化/history词→D-pad RIGHT选中×→LEFT回词→A搜索→结果正常；两条记录存在时逐条×确认删除首条，LocalStore剩1条“日常”、UI剩一个词和×、焦点在剩余×；再清空全部后历史空、文案“已清空搜索记录”。
- 追番/历史：种一条同ID追番+一条观看历史；断言favorites有(1)、历史(1)，观看历史垃圾桶存在且与卡片是不同视图、无任何`favorite-delete-*`或页尾清除；D-pad从history card→垃圾桶，确认删除后history0、watch-history-empty出现、header(0)、favorites仍(1)且收藏卡存在；最终绿色PASS。
- 我的→关于：About行可选中，A后进入弹窗且焦点为dialog关闭按钮；读取弹窗文本断言作者全串、版本0.11.2、源/参考标记及三URL、GPLv3标题及完整原文特征“TERMS AND CONDITIONS”、长度>30000；A关闭后焦点恢复About行。
- Host：**100% tests passed**；store单测覆盖removeHistory/removeFavorite隔离与保留其他状态；material断言cardDeleteWidth56/historyCardHeight114/posterCardHeight280/deleteIconSize33=22×1.5。
- ROMFS副本哈希与Kazumi LICENSE一致。

## 3. 版本、最终产物、部署

- 版本 **0.11.2**；NACP title `KazumiNX`；author `Kazumi contributors / Animeko contributors / PhoenixKawasaki`；version `0.11.2`。
- 最终正式包：

| 产物 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **53,207,709** | **`47C04908397CD6E7351E9D8E62A8D4303EA27BA27765C9B393F483B921E86737`** |
| `build-switch/KazumiNX-fixtures.nro` | 50,971,293 | `223BC176B2A567DFBC32E8DDEDA0E7CE69002B97EC2CD611416B703CAA8A3862` |
| `build-switch/KazumiNX-replay.nro` | 53,215,901 | `3C42B2C1549AD1D877755A842A9754F7D37615F63C6777C73928C1929206F92A` |

- MTP免Enter上传 **`KazumiNX-0.11.2.nro`**成功，NACP输出新作者与0.11.2；SD回读53,207,709B SHA=`47C04908…`一致。回读副本`build-logs/p23-simple-search-20261222/device-readback/KazumiNX-0.11.2.nro`。Sphaira选择 **0.11.2**。
- 相较前版NRO增约36KB，主要来自ROMFS完整GPLv3文本及About弹窗代码，不是臃肿字号回归。
- 部署脚本初次运行因编辑后缺失UTF-8 BOM被Windows PowerShell5.1误读；已恢复BOM并重新部署成功。此修复只涉及部署工具文本编码，不影响NRO内容。
