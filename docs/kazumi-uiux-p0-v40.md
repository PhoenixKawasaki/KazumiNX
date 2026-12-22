# Kazumi UI/UX P0 落地 v40：运行日志级别过滤

目标：给 v36 运行日志页增加级别过滤（全部 / 警告+错误 / 仅错误），让排查时不用在 120 行里手动找告警。

## 实现

- `core/log_tail.hpp` 新增 `filterLogLines(text, level)`：
  - level 0 = 全部原样；
  - level 1 = 含 `[WARNING]` 或 `[ERROR]` 的行；
  - level 2 = 只含 `[ERROR]` 的行；
  - 主机单测用混合 INFO/WARNING/ERROR 文本断言三种结果。
- `LogActivity`：
  - 保存读取的 `rawLog_`，新增 `bodyLabel_`、`filterLabel_`、`filterIndex_`；
  - 日志页顶部新增可聚焦/可触摸 `log-filter` RowButton「日志级别：全部」，右 chevron 继续使用 Material Icons `IconLabel`；
  - A/触摸循环：全部 → 警告+错误 → 仅错误 → 全部；
  - 切换时 `refreshLogBody()` 重新过滤赋值 `log-body`；空结果提示「当前级别没有日志。」；
  - 日志 `Log filter result level=N bytes=M`、`Log filter changed to warn/error/all`；
  - B 返回行为不变。
- Eden fixtures 回放：
  - 打开日志页后 `PASS log page opened`；
  - 聚焦 `log-filter` 并 A 三次：
    - warn：`Log filter result level=1 bytes=27`、`Log filter changed to warn`、`PASS log filter warn`；
    - error：`level=2 bytes=27`、`changed to error`、PASS；
    - all：`level=0 bytes=8828`、`changed to all`、PASS；
  - 再 B 返回「我的」，继续原侧栏与全部旧回归。

## 验证

- 主机单测通过：filterLogLines 三种级别断言 + 全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `FBD6FFF378C46ED9D617CC60166747BBAF5127C0C370CEEAACAC054C6C511487`.
- Eden fixtures：`build-logs/v0.4/02/20261220-131750-152/`
  - `Log filter changed to warn/error/all`、`PASS log filter warn/error/all`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：日志搜索/导出/实时刷新/更多行数；其它设置页（账号/网络代理/下载/规则管理）、播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
