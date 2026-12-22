# Switch真机反馈修复：Cursor遮罩、热门状态行、OSD控制重映射、分组搜索筛选（2026-12-22 02:50）

## 1. 用户反馈与本轮范围

用户附上真机截图并连续澄清要求：

1. Focus cursor穿到上下dock——应被dock遮罩。
2. 热门“已加载…”太靠上，并删除“· A 详情”。
3. Player OSD恢复**原来的显示样式**（不采用上一稿黑条窄栏重画）；仅做：
   - 按键提示改成一行、字体增大；
   - 默认显示调试信息且不关闭；
   - 关闭L/R；ZL/ZR ±10s；←/→ ±5s；
   - 长按任意ZL/ZR/←/→，向对应方向加速拖动进度条，进度圆点被手柄选中并拖动；
   - L3不透明度、R3静音、+弹幕速度、−弹幕字号。
4. 搜索筛选条件参照Kazumi截图（深色筛选页）：分组标题/副标题、排序下拉、题材标签chips、放送时间周几chips、评分排名/收藏分组。

## 2. 已实现

### 2.1 Cursor mask：延迟焦点描边归滚动视口裁剪

根因：Borealis `View::frameHighlight` 在整棵Activity绘制完后单独绘制焦点描边，内部 `nvgResetScissor` 清除了滚动视口的裁剪，所以部分滚出顶部的卡片描边会画到AppletFrame header dock上；底部同理。

修复：`third_party/borealis/library/lib/core/view.cpp::frameHighlight()` 在reset之后沿焦点祖先链找到所有`ScrollingFrame`，用`nvgIntersectScissor(vg, scroll->getX(), scroll->getY(), width, height)`逐层恢复裁剪，再画描边。保留原描边动画/颜色/超出卡片边缘的padding，仅在滚动视口内可见；上下dock不再被cursor穿透。侧栏也是滚动容器，同样受约束。

### 2.2 热门已加载状态

- `trendingStatusLabel_`新增`marginTop(6)`；原marginBottom12保留，使状态行从标签chips下移到更舒展的位置。
- 普通/分类完成文案删除 `· A 详情`；分别变为`已加载 N 部热门番组`、`「tag」分类已加载 N 部番剧`。状态仍纯信息不可点击，真实加载更多按钮仍在番剧卡片后。

### 2.3 OSD恢复原样式 + 一行大提示 + 默认调试

- 撤销上一稿黑色顶部带返回箭头/底栏状态胶囊/播放器倍速标签的布局，恢复：
  - 顶部深蓝半透明面板：title(22)、stats(16, marginTop6)；
  - 底部statusRow(pause/time)+进度条+提示；保留此前已验收的加载速率和暖黄seek预览、小N头像手柄。
- `kPlayerHint`改为单行：
  `A 暂停 · X 弹幕 · Y OSD · ZL/ZR ±10s · L3 透明度 · R3 静音 · + 弹幕速度 · − 弹幕字号 · ↑/↓ 音量 · B 返回`
  字号14→**16**，`singleLine=true`；1440/1080p模拟与1280窗口截图均能一行显示。回退确认提示仍临时替换文本，之后恢复此单行提示。
- `debugStats_`默认`true`；删除旧R3切换调试。默认显示 `time / duration | hwdec | codec | drop | 弹幕`，加载/错误/瞬态音量等优先提示仍可短暂覆盖，之后回调试行。

### 2.4 控制映射

| 控制器 | 新行为 |
|---|---|
| **L / R shoulders (LB/RB)** | **禁用**：注册消费型no-op，不触发OSD/seek，也不透传切换后台Tab |
| **ZL (LT)** | 后退10秒；支持长按加速拖动 |
| **ZR (RT)** | 前进10秒；支持长按加速拖动 |
| **← / →** | 后退/前进5秒；支持长按加速拖动 |
| **L3 (LSB)** | 切换弹幕不透明度100/70/40% |
| **R3 (RSB)** | 静音开/关 |
| **+ (START)** | 弹幕速度1.0/1.3/0.7×（不变） |
| **− (BACK)** | 弹幕字号100/125/80%（不变） |
| ↑/↓ | 音量±5（不变、支持重复） |
| A/X/Y/B | 暂停/弹幕/OSD/回返（不变） |

旧`RT静音`、`LT透明度`、`LSB倍速`已移除，保留内部mpv setSpeed但不再有快捷键。

### 2.5 手柄长按：选中并加速拖动进度圆点

`handleSeekInput(seconds)` + `pollHeldSeekRelease(now)`：

1. 初次按下：立即执行普通±5/±10相对seek并显示暖黄预览/目标圆点。
2. 控制器/键盘自动重复（Borealis repeat：约250ms延迟后100ms间隔）持续到达且保持≥420ms：进入held-drag模式，**不再连续发相对seek命令**；`scrubbing_=true`让36→40px小N头像成为当前被选中拖动的手柄，时间变暖黄并显示定位预览；大中央seek反馈卡隐藏避免遮挡。
3. 加速：以18秒时间线/真实秒起步，2秒内线性升至约120秒/秒；每100ms auto-repeat按实际dt累计方向移动，clamp到[0,duration]。实际效果是按住越久圆点向对应方向跑得越快。
4. 释放：重复停止>240ms由250ms OSD timer发现，只提交**一次绝对seek**到最终目标；释放后继续原自动隐藏/加载速率逻辑。
5. 触摸拖动路径保持原有original-down判定；不共用held方向，二者不冲突。

说明：此环境没有实体控制器长按注入；编译与普通按键重映射回归通过，但“长按全程加速→松手绝对seek”的现场手感仍建议真机确认。

### 2.6 搜索筛选：按Kazumi参考重构成分组面板

上部：
- 主标题`筛选番剧`24px；分组标题accent。
- **排序方式**：整行宽磁贴，显示当前排序（相关度/热度/排行/评分）+次级说明，点击循环并重新搜索，ID `search-sort`保留。
- **题材标签**：标题+动态副标题（`不限题材`/已选…）；7个方形描边FilterChip分两行（日常原创校园搞笑｜奇幻恋爱科幻），选中为Switch accent实心。支持最多两个标签AND组合：第一次填主标签，第二次填次标签；点已选取消，取消主标签时自动把次标签提升为主标签；第三项替换次标签保持主标签稳定。每次更新现有持久化模型`tag/tag2`并实际重搜。IDs `search-tag-option-1..7`。
- **放送时间**：标题+动态副标题；`放送季度`整行宽下拉循环不限/2026/2025/2024（ID `search-year`保留）；7个方形周几chips，可同时选最多两个星期（首播条件AND），副标题与组内状态实时更新。IDs `search-weekday-option-1..7`。
- **评分与排名**：分组标题+最低评分、排名上限、排名下限的原全宽选择tile，保留原循环/持久化/搜索ID `search-score/search-rank/search-rank-min`。

未伪造的能力边界：参考图中自定义任意标签、自定义日历日期、收藏状态“隐藏看过/抛弃”等当前数据模型/API没有对应字段，本轮没有放假按钮或假装实现；已落实现有可表达的排序、题材标签多选、季度、两个星期、评分/排名。恢复默认筛选会清空所有原有索引并触发主题式局部重建刷新所有chips；保留reset焦点ID。

## 3. 验证

- Host：**100% passed**。新增`filterTimelineItems`回归（all/favorites-only/empty）。
- Fixtures最终：`build-logs/v0.4/15/20261222-023709-693`
  - **80 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**。
  - 旧3×3 search测试替换为直接激活新分组chips：sort→heat, score→7.0+, year→2026, weekday周一→再选周二, tag日常→原创, rankMin100, rankMax1000，reset+历史删除/清空继续通过。
  - 播放器静音/透明度用例改走R3(RSB)/L3(LSB)并继续PASS；原LB/RB切换tab测试只在主界面执行，不进入player。
- 真实Eden 1280 dark：分组筛选实拍`docs/switch-feedback-20261222/search_filters_grouped_dark.webp`：标题/排序整行/题材标签两行/放送时间与周几可见，深色底色与Switch青accent协调。
- Fixture OSD lab真实mpv：`docs/switch-feedback-20261222/player_osd_final.webp`。确认已恢复深蓝原layout；顶栏默认完整debug；底部一行16px提示未截断；单行内容包含ZL/ZR,L3,R3,+/-新映射。

## 4. 产物与部署

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,393,017** | **`EC94EF853985766BF9A578A54043503ACA738C124F64B33196F2C5C522BF83FD`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,222,137 | `182B3AA074167F2E45F9BA7257FA1DDF3BB2AE5E552D43365F43619D956ACB65` |
| `build-switch/KazumiNX-replay.nro` | 38,466,745 | `425EC4FEF37127BC2E094EF61F7CEA0F0094080CAED69059419182BDFD78FAF9` |

### MTP实际状态（重要）

- 用户提示已连接后，本轮MTP多次可见。先回读设备现有包：**38,393,017B / `DF1E5C2B…`**，确认是上一轮“相关条目磁贴”的包，不是本轮EC94。
- 部署`EC94…`执行到`delete old: KazumiNX.nro`后`CopyHere`又长时间挂起；随后从设备回读仍是旧`DF1E…`hash。后台job取消。
- **因此Switch SD目前验证到的是DF1E旧构建，本轮EC94并未成功部署。** 本地最终包完整；下一次MTP稳定时重新部署并回读应得到EC94…；如设备仍显示旧hash请勿误认为已更新。
- 没有实体Switch交互注入；cursor遮罩/长按加速/分组chips均在Eden模拟与自动夹具验证，真机手感待用户复测。
