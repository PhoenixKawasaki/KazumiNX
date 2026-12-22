# KazumiNX v0.12.0：Switch 续航版手持读屏与触控尺寸审计

> **后续反馈：v0.12.0的56px统一视觉热区使密排筛选区过于粗壮，观感较v0.11差。已由 v0.12.1 回调，见 `kazumi-v0121-layout-correction-20261222.md`；本文保留为首次审计记录。**

## 1. 屏幕物理基准

- 目标：Nintendo Switch 续航版（HAC-001(-01)）内建 **6.2英寸** 1280×720 触控屏，16:9。
- 物理对角线157.48mm → 有效显示约 **137.3×77.2mm**。
- 像素密度约 **236.9 PPI** → **9.33px/mm**，单像素约0.107mm。
- 视角按手持约30cm；字号为逻辑px（Switch掌机模式1界面px=1物理像素），下表为**名义em尺寸/角度**，实际汉字墨迹小于em：
  - 12px=1.29mm≈14.7′
  - 14px=1.50mm≈17.2′
  - 15px=1.61mm≈18.4′
  - 16px=1.72mm≈19.7′
  - 17px=1.82mm≈20.9′
  - 19px=2.04mm≈23.3′
  - 24px=2.57mm≈29.5′
- 手持字号门槛：正文/说明/标签的**最低16px**；标题及以上不压小。之前OSD提示/统计、时间已按要求升16，本轮保留不动。

## 2. 文字体检结果与实际使用场景

| 原大小 | Token / 控件 | 实际出现位置 | 判定 | 本轮 |
|---|---|---|---|---|
| 12px | `kLabelSmall`（未用于当前可见界面） | 预留token | 极小，不能用于手持正文/说明 | **→16px**，防止以后误用 |
| 14px | `kBodySmall` | 推荐海报评分「评分7.9」；日志正文；详情角色演员/关系标签；搜索筛选摘要 | <1.5mm em，密集界面边缘小字，扫读吃力 | **→16px** |
| 15px | `kLabelMedium` | 设置/日志/搜索次级说明；人物/评论等辅助信息；海报列表副标题 | 1.61mm，长期看吃力 | **→16px** |
| 15px | `rowSubtitleFontSize` | 设置/搜索筛选等整行卡说明 | 同上 | **→16px** |
| 15px | `optionChipFontSize` | 热门tag、历史删除/热词、详情线路/集数、周几/选项chips | 既是说明文字又是触控标签，双小 | **→16px** |
| 16px | BodyLarge/Medium、headerAction font、player stats/hint/time | 正文、主操作、OSD提示等 | 达到最低门槛；OSD一行已放得下，不再涨 | 保留 |
| 17px+ | actionChip17、TitleSmall18、TitleMedium19、标题22–34 | 主操作、行标题、页标题、播放器标题 | 可读；只放大其触控热区 | 保留字号/按需icon+1 |

- 没有发现当前生产界面直接渲染12/13px硬编码字号；极小风险来自 tokens。
- 所有原来14/15px的语义一起抬到16，避免只修个别页面导致层级不一致；主标题/页面标题19–30不变。标签栏字体变大后仍能单行排两行15标签（浅色实拍确认）。
- 仍保留层级：大标题30/24/22，卡片标题19，二级标题18，body16，辅助16；通过颜色/字重/间距区分主次，不靠把文字缩到14。

## 3. 触控目标体检

目标：手持拇指。Switch ppi下48px=5.15mm，56px=6.00mm。本轮采用**56px最小热区**作为紧凑界面的折中底线（高于原34–44px，仍保持整体密度；标准7mm约65px，若进一步增大需牺牲首屏信息量）。

| 控件 | 修改前 | 问题 | 修改后 |
|---|---|---|---|
| 顶部动作「刷新」「只看追番」 | **104×34px**，34px≈3.65mm高 | 明显窄小、手指易点空 | `headerActionWidth=120`, **height56**，icon17→18；约120×56，高度6.0mm |
| 热门tag / 历史词 / 热度标签 `makeSuggestionChip` | paddingV7 + font15，无最小尺寸 | 字小、标签高约30多px | font16 + **minHeight56、minWidth56**，内容居中；实际宽度自然≥56 |
| 历史删除/关闭图标chip | padding7/12 + icon15，无最小宽高 | 关闭×尤其难点 | icon16 + **min56×56**，独立点击热区 |
| 详情动作「重新搜索」「加载更多评论」 | padding10/18 + font17，无最小高 | 高约40px左右 | font17保留，**minHeight56/minWidth56**、居中 |
| 详情线路/集数/来源chips | padding7/14 + font15 | 集数小格手指难选中 | font16，**minHeight56/minWidth56**；自动换行、既有焦点ID/几何导航不变 |
| 详情「加入追番」主按钮 | padding10/18 + font18，无最小高 | 主按钮但高度偏紧 | **minHeight56**，padding与字号保留 |
| 搜索题材chips | font16 padding8/16，无最小高 | 字可读但可点高度偏小 | **font16, minHeight56**, 自然宽度约≥64；仍直角描边/accent选中，不改变配色 |
| 搜索年份/评分/排名「输入」按钮 | 特殊padding 2/10，font16 | 实际可点高度约20px，最严重 | **minHeight56**、padding4/14，实测自然宽约60、文字显示完整；保持列内居中 |
| 其他整行操作（设置、日志、主搜索等） | 原padding与双行字自然height约≥50但未保证 | 单选副标题少的行可能<56 | 统一 **minHeight56** 防御性兜底，不增加额外margin |
| 播放器进度条触摸热区 | **44px≈4.72mm高** | 可拖但热区偏薄 | `kProgressHitHeight` **44→56**，6px视觉轨道/36px小N头像不变；上下呼吸padding自动居中 |
| 搜索单轨RangeSlider（评分/年份/排名） | 可见两个16×22方块thumb各自 gesture；轨道总高32 | 保留用户明确要求的小thumb观感，但thumb热区仅16×22很不好按 | 可见外观**仍16×22小方块、单轨、区间accent填充完全不变**；整条RangeSlider **高56px**，PanGesture移到整条热区；触摸任意位置自动选较近端点并拖动，再触摸会重新就近选择；D-pad当前hand/A切换不变 |

按钮仍采用Metro直角、Switch theme tokens，不新增圆角、不改配色、不改内容分区/卡片列数。增长的是文字尺寸与可点热区，因此首屏可能少显示约一行内容，滚动区域自然吸收；不靠隐藏关键操作腾位。

## 4. 视觉复核与无回归

- 最终 v0.12.0 **浅色生产实拍**：`docs/touch-readability-20261222/v0.12_search_light_large_text_targets.webp` — 搜索页正文/标签/大号chips/刷新按钮，文字无溢出，主次仍清楚。
- `docs/touch-readability-20261222/v0.12_range_light_enlarged_inputs.webp` — 年份/评分/排名范围卡：输入按钮「输入」文字清晰、min高度到位、轨道填充/小thumb未变，排行/评分文本留白足够。
- `docs/touch-readability-20261222/v0.12_fixture_all_checks_pass.webp` — 暗色最终fixture完整回放绿色**REPLAY COMPLETE - ALL CHECKS PASS**，并在中途实拍看到设置后的评分7.5–9.0/排名100–1000、实际accent区间和放大的输入/历史chips。
- 初次调整minWidth时输入按钮文字被center+min-width的Yoga测量压为0；浅色实拍发现后移除minWidth并改为自然水平padding14，重新实拍确认「输入」清晰显示。
- Host单测：**100% passed**（更新token断言：最小字号16、header120×56、optionChip16、touchTargetMin56与层级）。
- 最终fixture GUI完整跑到PASS完成；本轮`test_eden.ps1`自动日志解析因Eden写`last-run.log`遇到host Permission denied（模拟器stdout显示FileOpen失败；非应用断言失败），故不虚报脚本PASS计数。视觉完成标记由仅在全检查通过后才设置的fixture overlay提供。

## 5. 版本、最终包与部署

- 版本：**0.12.0**；作者phoenixkawasaki；标题KazumiNX。
- 最终产物：

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **53,245,505** | **`9F4EE158DF1955F8FFA2EB3D675A443051C7C20A78840B3E8BD3C6BB2DC6CEC8`** |
| `build-switch/KazumiNX-fixtures.nro` | 51,013,185 | `29B6DF2AA678ED0D22877D73C996908EA3BBDCD2594A897D3B2A90FC0B260F0C` |
| `build-switch/KazumiNX-replay.nro` | 53,249,601 | `1B35C8FDF3ED8929F942F5A419F03C3E42A534EBB5205C88F691FD28755800CF` |

- 免Enter MTP部署 `KazumiNX-0.12.0.nro`成功，`DEPLOY_EXIT=0`；SD回读 SHA=`9F4EE158…`与本地一致。回读副本`build-logs/p22-touch-screen-20261222/device-readback/KazumiNX-0.12.0.nro`。Sphaira选 **0.12.0**。
- 待真机手指确认：全条56px RangeSlider热区拖动实际手感、放大chips在整页滚动时的舒适度；纯物理角度为计算值，不代表临床可读性认证。
