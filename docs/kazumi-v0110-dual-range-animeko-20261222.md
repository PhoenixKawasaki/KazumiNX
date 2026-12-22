# KazumiNX v0.11.0：单轨双滑块范围条 + 1908 年份起点 + Animeko JSON-API 播放源

用户真机实测 v0.10.0 后追加需求：起止滑条连在一起，滑块缩小，两个滑块中间即筛选范围；放送年份从第一部动画片年份起算；加入 Animeko 的播放源。

## 1. 单轨双滑块 RangeSlider

旧版每项是两条独立 Slider。本版在 `borealis/views/slider.{hpp,cpp}` 新增 **`brls::RangeSlider`**：

- **每个条件只有一条连续轨道**，两个方向键/触控可拖的小方形拇指（16×22px，原22×28px；高度32比旧34更矮）。
- 轨道底层 neutral灰色，中央 `Rectangle` 填充 **Switch主题 accent**，`left = lowThumb中心`、`width = highX-lowX`；所以被两个滑块框住的亮色部分**就是实际生效范围**。
- 默认未设边界：下拇指在最左、上拇指在最右，整段为可选全范围；设了下限则从下限到上限之间发亮（若上限未设则一直到最右）。
- 触控：两个thumb各自 PanGesture 水平拖动（touch drag会聚焦相应thumb并按归一化位移更新）；D-pad左右连续按住调整当前聚焦thumb；**A切换起始/结束端点**，标题行直接提示“方向键调整 · A切换端点”。不再需要分别找两根轨道。
- RangeSlider事件重入保护：下界回调同步校正上界时，不会在外层再触发过期的high事件。
- 绘制顺序修正：thumbs在顶层、已选范围线在其下、全轨灰线在底。
- 三处统一应用：放送年份范围、限定评分范围、限定排名范围。手动“输入”按钮继续保留，精确填上下界/0清限；450ms debounce、A/B焦点、旧ID除旧循环tile均保留新handles/manual IDs。

实拍（fixture暗色完成画面）：`docs/ranges-emoji-20261222/v0.11-single-track-range-pass.webp`。画面可见评分/排名各自一条连贯轨道、较小方块thumb、两thumb之间整段accent色。

## 2. 放送年份起点：1908 第一部公映动画片

- `search_range::kYearMin` 1960 → **1908**：国际上首部公映动画影片通常指 Émile Cohl 的《Fantasmagorie》（1908-08-17）。
- 年份有效域 **1908–2026**（119个位置），滑条左端=不限/最早1908；手动校验和提示、帮助文案都改为1908–2026。
- API air_date范围、minScore/maxScore、rank范围实现沿用v0.10并已测试。

## 3. Animeko 播放源（JSON API providers）

Animeko默认web订阅 `https://sub.creamycake.org/v1/css1.json`（schema v2）共有25个media source：23个CSS/Web selector源、2个JSON API源。我们直接接入其中**两个可机读、无需登录/WebView的JSON API源**：

| Animeko源 | 注册显示名 | 搜索/剧集/取流 |
|---|---|---|
| `aniwatch`（Animeko tier4） | **Animeko·AniWatch** | GET `/api/animes?q=…&page=1&limit=20` → GET `/api/animes/{id}/episodes` → GET `/api/episodes/{episodeId}` 的`data.video_url`（含Referer/UA UA/Cookie b=b1按Animeko配置） |
| `xifan-dongman-next`（tier0） | **Animeko·稀饭动漫Next** | POST `/rest/v1/rpc/search_animes` → `/rpc/get_anime_detail`（按Animeko grouped sources→episodes）→ `/functions/v1/issue-web-playback` candidates按当前线路匹配URL |

实现：`src/core/animeko_playback_source.{hpp,cpp}`，加入`kazumi_core`。
- `queryAnimekoForSubject`：真实搜索 → 复用现有`chooseBestHit/matchAnimeTitle`做中英文标题/续季冲突判断 → 真实剧集列表；返回与Kazumi规则相同的`RuleQueryResult/Road/EpisodeItem`，所以既有线路/选集/自动选源/失败换源界面统一工作。
- `EpisodeItem.playUrl`用私有pseudo scheme `animeko://<source>/episode/<id>[?channel=…]`；用户点集后`resolveAnimekoEpisodeUrl`调用Animeko JSON播放接口，换成真实视频URL和mpv请求头；失败参与既有候选回退。
- `DetailActivity`在真实规则后追加两个synthetic rules（不改变原规则顺序/自动首选平局），自动/手动查询均分派给provider，PlayResolve检测scheme走Animeko解析。源栏会显示`源: Animeko·稀饭动漫Next · 重试`与`源: Animeko·AniWatch · 重试`，可作为手动源记忆。
- 明确边界：Animeko其余23个CSS selector/JS/WebView/Cookie源属于浏览器级抓取引擎，不是本次两个JSON API直连能覆盖，未宣称全量移植。稀饭Next端点在PC测试网络连接超时，因此其请求/解析由Animeko schema和离线host fixture验证，未完成实时取流；AniWatch API现场探明搜索/剧集/视频JSON字段且返回真实video_url。
- 新增host回归 `testAnimekoPlaybackSources`：AniWatch/xifan搜索JSON、roads、pseudo URL、播放响应、synthetic rule identity、MockHTTP完整三请求 provider查询与解析；全部通过。

## 4. ROMFS字体可复现修复

清理过程中发现干净构建的`romfs/font`只带emoji：CJK `font.ttf` 缺失于`src/resources/font`，另Borealis自带的`switch_font.ttf/switch_icons.ttf`也未复制，导致Eden诊断出现tofu。修复：
- 从随项目参考 `reference/wiliwili/resources/font/switch_font.ttf` 恢复8,364,840B的自定义CJK字体到`src/resources/font/font.ttf`（SHA256 `14EC9D09…`）。
- CMake增加每次构建从`BOREALIS/resources/font`复制`switch_font.ttf/switch_icons.ttf`到ROMFS font目录，避免再次缺字。
- 因此NRO从42.57MB增至53.25MB，主要是恢复完整CJK字体（生产UI中文完整）。这是必要修复，不冒充功能体积增长。

## 5. 版本、验证、产物、部署

- 版本MINOR **0.10.0→0.11.0**；NACP `KazumiNX / 0.11.0 / phoenixkawasaki`。
- Host：**100% passed**（含新增Animeko sources与range映射断言）。
- Fixture UI实测：GUI完整回放最终显示绿色 **`REPLAY COMPLETE - ALL CHECKS PASS`**。图为`docs/ranges-emoji-20261222/v0.11-single-track-range-pass.webp`。测试含新RangeSlider真实setRange路径（同触控/连续键路径）：
  - score7.5–9.0、year2020–2024、rank100–1000的显示lab值/实际搜索请求；确认三组各只有一个RangeSlider且所有thumbs父为该slider（不是分离轨道）。
  - 其后weekdays/tags/reset/history delete/clear全部完成；最终mpv shutdown后overlay仅在全检查通过后设置。
  - 说明：本轮后期本机`eden-cli`测试包装进程不稳定（能写stderr为0但长时间不退、虚拟SD日志未刷新）；因此最终以同一fixture NRO的GUI完整回放达到PASS完成标记为证据，未取得可供 `test_eden.ps1` 解析的新持久化日志/PASS计数。之前的80/76 PASS是v0.10之前历史证据，不当作v0.11计数。
- 最终产物：

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **53,245,505** | **`7AE3E5DB123F23414C13A1DCA4E2FAB3DE596DB1E90BA39A0B6AEDA365118107`** |
| `build-switch/KazumiNX-fixtures.nro` | 51,013,185 | `74A450D35F32F0DFB91E3E1B3E832978E2945E95259DD8FBE37BCF8786436313` |
| `build-switch/KazumiNX-replay.nro` | 53,249,601 | `7266A6221FC444F256ED36C6730F036543A7E8F514C9DE6B9EE000372BD14C28` |

- 免Enter MTP脚本实际部署：`KazumiNX-0.11.0.nro`53,245,505B，`DEPLOY_EXIT=0`；SD回读SHA=`7AE3E5DB…`与本地一致。副本`build-logs/p21-animeko-sources-20261222/device-readback/KazumiNX-0.11.0.nro`。Sphaira选 **0.11.0**。

## 6. 真机仍需确认

- 手指拖动小thumb与实体手柄D-pad长按/A切换端点；fixture覆盖同`setRange`事件和UI父子关系。
- AniWatch真实播放URL请求仅现场API探针到video_url，未在Switch上完成整片播放；XifanNext网络未到达，不应宣称当前可播。两个源仍会正常参与自动选择，失败不影响原规则。
