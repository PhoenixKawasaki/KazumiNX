# 2026-12-21 真机反馈修复：DM84 选集错位、播放结束/退出稳定性、弹幕合并与简体化

## 1. DM84《学生会也有洞！》点第 5 集播第 7 集

### 真机日志证据

用 MTP 拉回 Switch `sdmc:/switch/KazumiNX/last-run.log`（存档于
`build-logs/switch-real-20261221/`），用户操作对应：

```text
07:08:08.188 RuleResult rule=DM84 ok=true ... roads=3
07:08:16.581 PlayResolve failed rule=DM84 episode="5" attempt=1 error=no static m3u8/mp4 found in episode page
07:08:17.361 PlayResolve failed rule=DM84 episode="4" attempt=2 ...
07:08:18.065 PlayResolve failed rule=DM84 episode="5" attempt=3 ...
07:08:18.581 PlayResolve ok rule=Fantuan episode="第07集" attempt=4 fallback=yes
07:08:18.730 Player opened subject=554779 ep=7
```

### 根因

- 真网请求 `https://dm84.top/v/6290.html` 实测返回的 `play_list` 是倒序：
  线路 1 的链接文本/URL 为 `11,10,9,...,1`（`/p/6290-1-11.html` ... `/p/6290-1-1.html`）。
- `RuleEngine::parseRoadsHtml()` 把**网页出现顺序的序号**写进 `EpisodeItem.index`，
  所以页面显示「5」的条目实际 `index=7`（第 7 个位置）。
- 该 index 同时被用作历史/续播集号、弹幕集号、以及跨源取流回退的匹配键。
  DM84 页面为动态播放壳无直链 m3u8，解析失败回退其它精确源时按 index=7 去匹配，
  于是 `Fantuan` 的「第07集」被选中并打开，`Player opened ... ep=7`。

### 修复

- `src/core/rule_engine.hpp/.cpp` 新增并导出纯逻辑：
  - `episodeNumberFromTitle()`：识别 `"5"`、`"第5集"`、`"第05话 ..."`、`"EP07"`、
    `"E05"` 等编号标题；忽略 BOM；遇到 `"86-..."`/`"特别篇"` 等无编号标题返回 0。
  - `normalizeEpisodeOrder()`：一条线路内**所有标题都能解析为互不重复的正整数**时，
    用标题编号作为 `EpisodeItem.index` 并按编号升序稳定排序；否则保留原顺序。
- `parseRoadsHtml()`、`parseApiRoadsJson()`（nested/delimited 两条路径）在生成 Road
  前统一调用。DM84 现在按 `1..11` 排列，点击标题 `5` 对应 index 5 与 `/p/6290-1-5.html`，
  回退其它源时也匹配第 5 集。
- 主机单测新增：倒序 `11..1` HTML → episodes 升序、`eps[4].index==5` 且 URL 指向 5；
  标题编号解析；非数字特别篇保持原顺序。

## 2. 播放完毕后报错闪退 / 其它情况闪退

### 现状与证据限制

- 真机拉回的 `last-run.log` 末尾为 `AppletHookType_OnExitRequest` → `Exiting...` →
  `Media playback state off` → `Progress saved` → `delete AppletFrame`，没有 `std::terminate`
  或异常记录；该日志是用户重新启动后的最后一次会话，无法回放更早的闪退现场。
- 桌面会话处于锁屏时无法继续 Eden 真实播放到结尾的复现实验（截图只得到 Windows 锁屏）；
  MTP 当前也已断开，无法拉取 Atmosphere crash report。以下为针对已发现高风险点的修复。

### 修复/加固

1. **`mpv keep-open`: `no` → `yes`**（`src/view/mpv_core.cpp`）。原设置在文件播放结束（EOF）
   时立即销毁视频链路/deko3d 资源，而 `VideoView::draw()` 每个 UI 帧仍调用
   `mpv_render_context_render()`；这是「播放完毕就出错」最可疑的时序。参考同平台已验证的
   wiliwili 也使用 `keep-open=yes`。现在 EOF 保留最后一帧与解码链，直到用户退出。
2. **播放结束可见反馈**：`updateOsd()` 检测 `eof-reached` 后保持 OSD 显示
   「播放完毕 · 按 B 返回选集」；错误提示逻辑保留。
3. **修复 mpv 回调线程竞争/UAF**：`MpvCore::frameCallback_` 原为 mpv 渲染线程与 UI 线程
   无锁读写的 `std::function`，退出播放/EOF 附近可能与 `PlayerActivity` 析构竞态。新增
   `callbackMu_`；`setFrameCallback`/`wakeup` 加锁；UI 线程任务执行时重新读取当前回调，
   已被析构清空则不再访问失效的 Player 指针。`wakeup` 不再在 mpv 线程接触 UI 对象。
4. **EOF 诊断日志**：`MPV_EVENT_END_FILE` 的 `EOF` 记录 `mpv playback ended eof`；
   `PlayerActivity` 析构前后记录 `Player closing subject/ep`、`Player closed`，便于真机
   再次复测定位。
5. **退出时不再排队等待网络超时**：
   - `ImageLoader::shutdown()` 清空尚未开始的封面队列，只等待当前下载；
   - `TaskWorker::shutdown()` 清空待处理主队列与背景队列（此前只清背景队列），
     避免退出时还可能依次执行多个慢请求/超时；运行中的任务仍 join。
   这缓解退出/切页时因后台队列拖延导致的卡死、被系统终止或异常退出。

> 这些是针对可疑根因的确定性加固；因 Eden 桌面锁屏无法完成「真实播放到 EOF」复现回归，
> 需真机复测确认。如果仍闪退，请保持 MTP 连接或提供 Atmosphere crash report / 新的 last-run.log。

## 3. 弹幕自动合并 + 繁体转简体

### 行为

- `danmakuSourceMode == 0`（默认「自动」）的语义改为**自动合并全部可用源**：
  - `DanmakuSourceRegistry::mergeWith()` 独立尝试每个已注册源（先 bgmId 映射，再标题搜索）；
  - 每个成功源的全部弹幕合并，按 `(时间, 类型, 颜色, 文本)` 精确去重，按时间稳定排序；
  - 多源成功时 `sourceName="合并·弹弹play+弹弹play中转"`，OSD 显示总条数；只有一个源
    可用时显示该源原名称（例如「弹弹play中转(2716)」），不虚标合并。
  - 模式 1/2 仍是「优先弹弹play / 优先中转源 + 失败回退另一源」，旧设置值与持久化不变。
  - 设置页标签更新为「弹幕源：自动合并全部」，说明「自动合并所有可用源并去重（繁体自动转简体）」。
- `DanmakuApi::fetchCommentsByEpisodeId()` 请求参数 `chConvert=0` → `chConvert=1`：
  官方/中转评论接口统一请求简体输出，解决《学生会也有洞！》第一集等以繁体字幕组弹幕为主的问题。
- `PlayerActivity` 新增日志 `Danmaku loaded source=... entries=... mode=...`。

### 真网接口验证（中转源，Windows host）

- `search/anime?keyword=学生会也有洞` → `animeId=19308`，`tvseries`，12 集。
- `/api/v2/comment/193080001?withRelated=true&chConvert=0`：2737 条，其中可识别繁体用字样本
  702 条（原样返回）。
- `/api/v2/comment/193080001?withRelated=true&chConvert=1`：2737 条，繁体标记样本 0 条，
  首屏样本为「签 / 签！ / 20261007签 / 签~」等简体；响应已存档
  `build-logs/danmaku-merge-20261221/ep1-chConvert1.json` 与 `probe.txt`。
- `withRelated=true` 对比 `withRelated=false`：2737 vs 40 条（相关弹幕池已合并）。
- 说明：当前 Switch SD 卡未发现 `dandanplay.txt` 凭证，所以官方主源会快速跳过；自动模式
  实际只有中转源可用，但已合并其 related 池并统一为简体。如果日后配置官方凭证，
  同一自动模式会真正合并两源并去重。

## 4. 验证与发布包

- 主机单测（`bash scripts/build_host.sh`）：100% passed，包含新增选集归一化与弹幕合并/去重/
  chConvert 断言。
- Switch 严格离线回放（新 fixtures 包）：
  `build-logs/v0.4/05/20261221-092118-103`，77 PASS / 0 FAIL / `mpv shutdown done` / 纹理错误 0。
- 最终发布包：`build-switch/KazumiNX.nro`，30,101,693 B，
  SHA-256 `8B0B1088C906B90E7EC4B629B14E658DC972A8401FE10C8CC2E3508AACDAA75F`。
- 09:10–09:22 部署时 MTP 已断开（Shell 便携设备枚举只剩本机两个磁盘），**本包尚未写入 Switch**。
  重新打开 MTP 后运行 `scripts/deploy_mtp.ps1` 即可部署并读回校验。
- 未完成：真机 / Eden 交互复测（桌面锁屏）；以上崩溃加固需真机确认。P1 仓库治理、git commit 未做。
