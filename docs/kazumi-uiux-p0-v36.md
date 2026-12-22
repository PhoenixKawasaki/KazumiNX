# Kazumi UI/UX P0 落地 v36：运行日志页

目标：在「我的 → 应用」补一个可查看的运行日志页面（last-run.log 最近 120 行），开始补齐设置里的日志入口。

## 实现

- 新增 `core/log_tail.hpp::tailLines(text, maxLines)`：
  - 取文本末尾最多 maxLines 行；
  - 忽略单个尾部换行，返回内容不带尾换行；
  - 主机单测覆盖 2/1/10 行、无换行、maxLines=0。
- 新增 `pages/log_activity.hpp/.cpp`（加入 CMake `KazumiNX` 源）：
  - `LogActivity::createContentView` 读取 `sdmc:/switch/KazumiNX/last-run.log` 最后 32KB，再用 `tailLines(...,120)` 截取最近 120 行；
  - 标题「运行日志」、副标题「last-run.log 最后 120 行 · 用于问题排查」；
  - 只读正文 `log-body`：12px、行高 18、左对齐，放在 `ScrollingFrame + AppletFrame` 中，B 返回；
  - 空文件/不存在时显示「暂无日志内容。」；
  - 日志 `Log page opened bytes=N`。
- `MainActivity::buildProfileTab`：
  - 「应用」分组标题后、关于之前新增 `app-log` RowButton「运行日志」；
  - A/触摸 push `LogActivity`；焦点顺序追加在 player-settings 之后，原有焦点/ID 不变。
- Eden fixtures 回放：
  - 从播放与弹幕设置返回后，在「我的」按 DOWN 聚焦 `app-log`，A 打开日志页；
  - `Log page opened bytes=8836`、`[Replay] PASS log page opened`；
  - B 返回「我的」→ B 回侧栏 → 继续原有搜索/设置/播放器全部回归。

## 验证

- 主机单测通过：`tailLines` 纯函数断言 + 全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `EC4C866EEA9DCC75C66140F2AE7F3FDFB16602B27559EAD55C4C6798B65C8BD3`.
- Eden fixtures：`build-logs/v0.4/02/20261220-124803-654/`
  - `Log page opened bytes=8836`、`PASS log page opened`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：日志过滤/搜索/导出、实时刷新、其它设置页（账号/网络代理/下载/规则管理）、播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
