# KazumiNX v0.10.0：Emoji 裁切修复 + 搜索年份/评分/排名双端范围输入

用户真机反馈实测通过后指出两项：emoji右侧和下侧裁切；搜索放送的季度、限定评分、排名应可用滑动进度条或手动输入限定范围。本版两项目均已实现、回归并部署。

## 1. Emoji 右侧/下侧裁切根因与修复

### 根因

原图集生成把 NotoColorEmoji glyph SVG 强制放入 `viewBox="0 -1024 1024 1024"`，但真实彩色路径超出这个框：样本 ©/😀/👍/😍/🔥/🎉/⚡ 在x/y正向均越界。48×48 cell 的 alpha 检查：

- 4032 槽中，**3535个槽右边框有非透明像素、3958个槽下边框有非透明像素**；
- 部分glyph如⏩（cell10）/©（cell0）明显右侧或底部缺失。
- 运行时以 `1.08×fontSize` 绘制48 cell并保留1.15 advance，并非Label view宽度不足；素材源头已被切。

### 修复

- 用原同一份 NotoColorEmoji v2.055字体重新从SVG栅格化全部3984个glyph（1442单码点+2542独立复合序列；不是截图缩放补边）。
- supersample画布：源viewBox **`-512 -1536 2048 2048`**，渲染192×192；逐glyph检查边界，**无任何glyph触及源画布四边**。
- 对所有glyph取统一union bounds `[51,55,164,168]`，共用居中裁剪窗 `(47,51,168,172)` 121×121，再LANCZOS压到48×48，保持相对字号、形状一致并有约2px透明安全边。
- 重新生成彩色atlas **3072×3024 RGBA**：10,018,627B；shadow atlas **1536×1512**：815,351B。
- 边界复核：48 cell外沿残余alpha最大仅5/255（缩小时抗锯齿ringing），无>8的边界像素；视觉为完整圆形/完整⏩箭头。
- 生成脚本：`build-logs/emoji-color-assets/generate_full_atlas.py`（修正版），旧cropped备份`noto_color_emoji_48_cropped_backup.png`。

实拍：`docs/ranges-emoji-20261222/emoji_full_glyphs_dark.webp`（fixture EmojiLab真实Borealis Label，深色）；普通、居中、右对齐、单行截断、换行、动画、Button内emoji均完整无缺边。

## 2. 搜索年份/评分/排名：双端滑条 + 手动输入

### 数据与查询

- `SearchPreferences`新增`maxScore`, `yearFrom`, `yearTo`；保留原`minScore/year/rankMin/rankMax`读写兼容。旧单年`year=2026`加载时迁移成`yearFrom=yearTo=2026`。原测试的legacy roundtrip与新range roundtrip均保留。
- 评分/年份：0=该侧不限；有效区间两端都包含，状态刷新保证低端≤高端。手动输入会按侧调整另一端避免逆序；滑条同步跟随。
- 放送年份UI范围**1960–2026**；评分**0.0–10.0，步进0.1**；排名**0–10000**（0 clear，不小于1有效）。排名原本上下界语义保留：rankMin起始名次、rankMax结束名次。
- `BangumiApi::searchSubjects`末尾追加可选`maxScore=0.0, yearTo=0`（不破坏旧调用）；真实请求：
  - `rating`: `[">=7.5","<=9.0"]`（可只有一边）
  - `air_date`: `[">=2020-01-01","<2025-01-01"]`（支持只填起始/只填结束；旧单年调用仍生成同年上下界）
  - `rank`: `[">=100","<=1000"]`沿用真实过滤。
- UI连续滑动用450ms debounce，拖动时数字即时更新，停止后才save/search一次，避免几十个网络请求；手动输入同样走同一commit。
- 失效输入（NaN、尾随垃圾、越界、空评分）拒绝并显示明确提示，不改状态。数字键盘openForNumber用于年份/名次，文本数字键盘openForText用于可小数评分。

### UI

- 统一的Metro RangeCard：标题、两侧当前值、两个`输入`方键、两条水平滑条；每条滑条是实际可触摸拖动的Borealis Slider（修成直角小方形thumb、方形track，随Switch主题accent/fill）。
- 左侧滑条控制最低/起始，右侧最高/结束；DPad左右拖动自动重复；手动输入`0`可清空该侧。现有标签chips、周几chips、排序、持久化、恢复默认筛选、搜索历史全部保留。
- `search-year`,`search-score`,`search-rank`,`search-rank-min`旧循环tile替换为以下新IDs：
  - handles:`search-year-from-handle`, `search-year-to-handle`, `search-score-min-handle`, `search-score-max-handle`, `search-rank-min-handle`, `search-rank-max-handle`
  - manual inputs:`...-input`，显示值label:`...-handle-value`。
- 实拍：`docs/ranges-emoji-20261222/range_sliders_top_dark.webp`。深色实拍发现Borealis Slider在COLUMN里`setWidth(0)+grow`只扩高度导致轨道宽0，已改`setWidthPercentage(100)`；重拍看见完整长轨道/方形thumb。评分与排名卡使用同一builder并通过fixture数值验证。

### 自动验证

- Host新增`core/search_range.hpp`纯逻辑：年/分/排名映射边界、评分文本解析、pair协调；新增API upper-bound/date-range JSON断言、SearchPreferences range roundtrip和legacy single-year迁移；旧测试全部保留。**100% passed**。
- Fixture的真实Slider `setProgress`事件注入（触控/手柄共同路径）：score7.5–9.0、year2020–2024、rank100–1000；读取6个UI值label并验证实际请求 `minScore=7.5 maxScore=9.0 yearFrom=2020 yearTo=2024 rankMin=100 rankMax=1000`；随后周几/chips/reset继续通过。
- 最终fixture：`build-logs/v0.4/20/20261222-074027-151`，**76 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**。PASS数由80→76是合并移除了旧离散阈值/重复断言，不是回归删除其他功能；脚本全部断言通过。

## 3. 最终包与部署

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **42,572,921** | **`FA57EF98A624C6CD89960ADBB7B1DA655D7D1AC6105C307FA4BA6A6045B716D2`** |
| `build-switch/KazumiNX-fixtures.nro` | 40,336,505 | `20E68A782B2443F57E8186D1A83A54974744BAA409FBACDC996A40854C63EC93` |
| `build-switch/KazumiNX-replay.nro` | 42,577,017 | `D596E38D230F285A5B11CEEAA0C836CE6EF9AB1327602FC044494A100D9CDC74` |

- 版本MINOR递增 0.9.3→**0.10.0**，NACP title KazumiNX/author phoenixkawasaki/version0.10.0。
- 免Enter MTP脚本再次一次成功：`KazumiNX-0.10.0.nro` 42,572,921B `DEPLOY_EXIT=0`；SD回读hash=`FA57EF98…`与本地完全一致。副本`build-logs/p20-ranges-20261222/device-readback/KazumiNX-0.10.0.nro`。Sphaira选 **0.10.0**。
- NRO增大主要来自新atlas PNG（约+4.0MB），符合修复原有全部3984 glyph需要；基础纹理仍3072×3024 RGBA/same GPU footprint，未增纹理数量。

## 4. 尚未在实体手柄上逐一操作的项目

- 滑条DPad连续拖动由Borealis Slider实际控件路径；fixture通过相同progress事件触发并验证请求/显示；实体长按/触摸手感与Switch数字键盘输入仍需用户真机确认。输入法的桌面fixture环境不等同于Switch软键盘。
