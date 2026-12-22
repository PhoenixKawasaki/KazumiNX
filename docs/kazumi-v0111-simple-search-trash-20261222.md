# KazumiNX v0.11.1：从0.11观感基线精简搜索、重排内容与内嵌垃圾桶

依据用户最终确认的方向：
1. 从0.11入手，撤销0.12字号/触控试验造成的臃肿观感；
2. 搜索框/搜索记录/清空搜索记录三项保留；重新排版；
3. 搜索“加载更多”使用推荐页同款样式；
4. “追番”的追番和历史不放在页尾批量清除，而在**每一张番剧卡片内部加垃圾桶按钮**，分别删除追番或观看记录。

## 1. 回到0.11观感

`src/core/ui_typography.hpp`、`ui_material.hpp`、main/detail cards helpers、RangeSlider、OSD全部回退到0.11基线：

- LabelMedium15、BodySmall14、LabelSmall12、rowSubtitle15、optionChip15；不再统一抬16。
- header action恢复104×34/icon17；取消所有新增touchTargetMin和minHeight/minWidth约束、居中改写。
- RangeSlider恢复32高、thumb独立gesture（可见仍16×22、单轨、accent区间不变）。
- OSD命中高度仍44。v0.12/v0.12.1只是被用户否决的试验，不构成0.11.1的上游；报告保留为历史记录。

## 2. 搜索页最终排版

内容根不再重复输出页面大标题“搜索番剧”；搜索框自己承担标题和唯一输入入口。按从上到下：

| 顺序 | 组件 | 说明 |
|---|---|---|
| 1 | 搜索框整行卡（ID search-box） | 浅色白卡+细微outline、左侧标题“搜索番剧”/操作提示、右侧chevron；A或轻触弹键盘 |
| 2 | 状态/结果反馈 | 输入后紧贴搜索框下方：正在搜索→结果计数/失败，其后是海报网格；空闲时status隐藏，不占空文字行 |
| 2a | 结果更多（仅多页） | **与推荐页同款** makeHeaderAction：`kExpandMore + 加载更多`、primary accent实心、右边框；居中footer顶部8底部12、左边距0。不再用整行说明卡“继续加载下一页搜索结果”。点击仍守searchLoading/searchHasMore并追加去重 |
| 3 | “搜索记录”标题+history chips | 在结果区域之后（没有结果/空闲时紧跟搜索框），沿用0.11灰色section标题，历史词点击重搜；每条×已删除，仅保留词本身 |
| 4 | “清空搜索记录”整行卡（ID search-clear-history） | 位于历史列表末尾，确认后清除本地搜索历史并显示“已清空搜索记录”，不影响收藏与观看历史 |

- 删除：排序方式、15个题材、放送日期、年份/评分/排名滑块与输入、周几、恢复默认筛选、热门搜索。搜索页不再有任何过滤入口或过滤摘要。
- `performSearch`现在只调用`api.searchSubjects(keyword,kSearchPageSize,offset)`：Bangumi默认相关度、无评分/年份/排名/星期/标签条件；旧store中的searchPrefs不读取。结果状态、空结果文案、错误重试、分页、去重仍保留。
- **交互加固**：从历史词发起搜索时，先把焦点移到稳定的清空按钮，再异步`brls::sync`重建历史列表；避免旧版点击历史词时在自身点击回调里清空父容器导致悬空焦点/卡住。实拍验证历史词点击后正常出结果，再清空成功。
- 空搜索记录仍显示“暂无搜索记录”小字；初始空闲状态仅见搜索框、搜索记录、清空记录三项。

## 3. 追番与历史：每张卡片内垃圾桶

不再有页面末尾“清空观看历史”或任何批量清除整类入口。用户要求改回卡片级单项删除。

### 追番海报卡

- 每张“我的追番”海报卡的封面右上角叠放44×44px垃圾桶按钮，ID `favorite-delete-<bgmId>`；这是加在卡片内部的最后绘制子视图，卡片封面、标题、评分、尺寸与网格列数未变。
- 深色半透明底+浅红描边+浅红Material Icons垃圾桶，在白封面/深色封面/浅深主题上都明显；聚焦时显示主题高亮框。
- 点卡片本体照旧进详情；点垃圾桶只触发删除确认，不误进详情。

### 观看历史行

- 每条最近观看历史行内 `[封面][标题/看到集数][垃圾桶][chevron]`，垃圾桶44×44px、错误色描边/淡红底/错误色垃圾桶，ID `watch-history-delete-<bgmId>`。
- 位于卡片内部、chevron左侧，保持原有封面/进度文案/可点进详情；删除后同时移除该条目的本地播放进度（resume从同一`HistoryEntry`读取）。
- 空列表分别保留“暂无追番记录…”和“暂无观看历史。”空态，标题计数随删除更新 `(N)→(N-1)`。

### 删除语义

- 新增 `LocalStore::removeFavorite(int)` 与 `LocalStore::removeHistory(int)`，按目标bgmId只删一类中的该一条，只有确实删除才save。
- 删除追番不删除同作品的观看历史；删除观看历史不取消追番，不清空搜索记录/偏好线路。
- 操作前都有明确确认框：
  - “将「名称」从追番中移除？”
  - “删除「名称」的观看记录？该条目的本地播放进度也会清除。”
- 确认后`rebuildForTheme`重建并在下一帧保留到稳定的下一张垃圾桶（优先同类剩余项；无剩余则另一类按钮；都空则`tab-3`），不会因删掉当前焦点的卡片而失焦。
- 新增`icons::kDelete=0xE872`（Material Icons trash），Host断言码点。

## 4. 实拍/回归证据

- `docs/simple-search-trash-20261222/v0.11.1_search_rearranged_dark.webp`：暗色最终搜索页。顶部搜索框（不再重复大标题）→“搜索「日常」已找到2部番剧”→两海报→搜索记录“日常”→底部清空搜索记录；有清晰留白和正确层级，无排序/题材/年份/评分/排名/周几/热门词。整体字号回到偏好更紧凑的0.11。
- `docs/simple-search-trash-20261222/v0.11.1_favorites_history_trash_buttons.webp`：暗色最终追番与历史页。上半“我的追番(1)”海报封面右上角垃圾桶（聚焦高亮描边）；下半“最近观看历史(1)”行内在chevron左侧淡红垃圾桶，卡片结构完整。按钮都在卡片边界内部，没有任何页尾清理行。
- `docs/simple-search-trash-20261222/v0.11.1_fixture_all_checks_pass.webp`：最终fixture绿色**REPLAY COMPLETE - ALL CHECKS PASS**，页面为空态计数0/0，证明两项删除均已实际执行、计数/空态更新，且最终焦点/退出正常。

### fixture最终覆盖的新回归

- 简化搜索DOM只存在search-box/search-clear-history/history-word-0，已移除sort/tag/handle/reset/history-delete等ID不存在；
- 点历史词→status显示已找到、subject-980/981结果卡存在；
- 清搜索记录确认→searchHistory空、空态/提示变化；
- 进追番页：种子使同一条目同时有追番卡与历史卡，assert两个不同父容器的垃圾桶均存在、无页尾clear-all；
- 确认删追番→favorites空、history条数不变、历史垃圾桶仍存在且成为焦点；
- 确认删历史→history-1、header计数更新，若归零显示空态；搜索记录保持空未受影响；最终PASS。

### Host

- `scripts/build_host.sh`：**100% tests passed, 0 failed**。
- Store测试用两条收藏+两条历史验证removeFavorite/removeHistory仅移目标；同ID另一类保留；其他条、resume、搜索历史保留；删后序列化/重载一致；重复删返回false。
- Token断言恢复0.11原值（14/15/16层次、header104×34、optionChip15），不再断言touchTargetMin。

## 5. 最终产物与部署

- 版本：**0.11.1**（从0.11线出的小版本；作者phoenixkawasaki）。`docs/versioning.md`/README已更新。
- 最终正式包：

| 产物 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **53,171,777** | **`754ABDAFF87A9D77336663288E344B3174FCC171432166389D2325203BAA90CE`** |
| `build-switch/KazumiNX-fixtures.nro` | 50,935,361 | `BEEE83C9079B8E2EAE5C702F2B3C3CA0A0C8152B0E12B99644255245EC865F35` |
| `build-switch/KazumiNX-replay.nro` | 53,175,873 | `5B73E317F91C5604EC283D2E9E8AEA72BA0632979B8B820E1B5BD7716C0D5900` |

- MTP免Enter上传`KazumiNX-0.11.1.nro`成功，NACP `KazumiNX / 0.11.1 / phoenixkawasaki`；SD回读53,171,777B SHA=`754ABDAFF87A…`与本地一致。副本`build-logs/p23-simple-search-20261222/device-readback/KazumiNX-0.11.1.nro`。Sphaira选 **0.11.1**。
- 注意：0.12.x包及截图是此前已否决的试验版本，真机/存储上可能仍保留旧版文件；发布/体验以0.11.1为准。
