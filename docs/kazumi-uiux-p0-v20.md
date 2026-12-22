# Kazumi UI/UX P0 落地 v20：搜索筛选偏好持久化

目标：把 v7~v14 搜索排序/最低评分/年份/排名上限/星期筛选保存到本地 store，重启后恢复，避免每次重新调整。

## 实现

- `LocalStore` 新增 `SearchPreferences{sort,minScore,year,rankMax,weekday}`：
  - `searchPreferences()` / `saveSearchPreferences()`；
  - `store.json` 新增顶层 `searchPrefs`；
  - 旧 store 无该字段自动默认（sort=match/minScore=0/year=0/rankMax=0/weekday=0）；
  - 加载时校验 sort 白名单、minScore clamp 0–10、year/rankMax≥0、weekday clamp 0–7。
- `MainActivity`：
  - `createContentView` 首次创建时 `loadSearchPreferences()`，按保存值找到对应 RowButton 循环 index，并打印 `Search prefs loaded sort=... minScore=... year=... rankMax=... weekday=...`；
  - 五个筛选按钮（排序/评分/年份/排名上限/星期）改变 index 时立即 `saveSearchPreferences()`；
  - 主题重建不会重复加载而覆盖当前内存值；新 MainActivity 实例从 store 恢复。
- Eden fixture：
  - 脚本启动前清空 `store.json`，首轮日志应显示默认 `Search prefs loaded sort=match minScore=0.0 year=0 rankMax=0 weekday=0`；
  - 走完排序 heat / 最低评分 7.0 / 年份 2026 / 排名 1000 / 周期一后，脚本读 SD `store.json.searchPrefs`，断言这些值全部持久化；
  - 同时继续验证同一 store 里的 `playerPrefs.danmakuSpeed≈1.3`（v19）。
- 主机单测 `LocalStore` 保存→JSON→加载 搜索偏好往返断言。

## 验证

- 主机单测通过：SearchPreferences roundtrip + 全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,819,069 B，SHA-256
  `EAAB10EE99C463E0C67E5775694811ABF5504244412C71AD923EFDDF71C1DCA1`.
- Eden fixtures：`build-logs/v0.4/02/20261220-065433-912/`
  - 启动默认 `Search prefs loaded sort=match minScore=0.0 year=0 rankMax=0 weekday=0`；
  - 搜索五档筛选全部回放通过；
  - `store.json.searchPrefs = {"minScore":7.0,"rankMax":1000,"sort":"heat","weekday":1,"year":2026}`；
  - `PASS persisted danmaku speed 1.3` 与 playerPrefs 检查继续通过；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 未连接，本包尚未部署。
- 未完成：多选筛选 BottomSheet、图片搜索、搜索建议、筛选 UI 的保存提示；播放器剩余控制（亮度/锁定/字幕音轨/清晰度/跳过时间）、设置分区、离线下载等。真机未验收。
