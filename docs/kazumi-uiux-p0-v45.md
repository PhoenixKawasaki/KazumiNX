# Kazumi UI/UX P0 落地 v45：弹幕源模式设置

目标：在播放与弹幕设置页补「弹幕源：自动 / 弹弹play / 弹弹play中转」模式，实际影响播放器加载弹幕时的源选择，并持久化。

## 实现

- `PlayerPreferences` 新增 `danmakuSourceMode`（0 自动、1 弹弹play 主源、2 弹弹play中转；clamp 0..2）；`store.json.playerPrefs.danmakuSourceMode` 保存/加载；主机单测 roundtrip（含默认 0）。
- `DanmakuSourceRegistry` 新增 `load(bgmId, episode, subjectName, sourceMode)`：
  - 0：按原顺序尝试全部内置源；
  - 1：仅 `sources_[0]`（弹弹play）；
  - 2：仅 `sources_[1]`（弹弹play中转）；
  - 越界回退自动。
- `PlayerActivity::loadDanmakuAsync` 捕获当前 prefs 的 mode，调用上述 overload；默认 auto 行为完全不变。
- `PlayerSettingsActivity` 新增 `ps-danmaku-source` RowButton：
  - 标题显示「弹幕源：自动 / 弹弹play / 弹弹play中转」；
  - A/触摸循环 0→1→2→0，立即保存并刷新 label；
  - 日志 `Player settings danmaku source mode 1/2/0`；
  - 顶部摘要/重置默认同步（重置把 source mode 回 0）。
- Eden fixtures 回放：
  - 设置页亮度循环后，程序滚动聚焦 `ps-danmaku-source`；
  - A×3 验证 mode 1、2、0；`PASS player settings danmaku source -> 1/2/0`；
  - 之后继续 volume/reset 与全部旧回归；
  - `test_eden.ps1` 新增六条 source mode 日志/PASS 断言。
- 注：本轮回放验证设置 UI/持久化/默认 auto 回放；固定主源/中转源的实际网络路径由 registry 分支实现，未在离线 fixtures 中强制命中（auto 仍覆盖正常弹幕加载）。

## 验证

- 主机单测通过：PlayerPreferences.danmakuSourceMode=2 roundtrip/default 断言 + 全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,962,429 B，SHA-256
  `24F18E52507E2B67FC007DED7B0154F8598CAA36940EE0A73C39A2025D315444`.
- Eden fixtures：`build-logs/v0.4/02/20261220-140357-207/`
  - `Player settings danmaku source mode 1/2/0`、`PASS ... -> 1/2/0`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：弹幕发送/搜索、弹幕源可用性自动探测/列表页；播放器锁定/字幕音轨/清晰度/跳过时间、其它设置页等。真机未验收。
