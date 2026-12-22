# Kazumi UI/UX P0 落地 v43：运行日志行数上限切换

目标：运行日志页在级别过滤/导出/刷新之外支持行数上限切换（120 / 240 / 60 行），方便查看更多历史或聚焦短日志。

## 实现

- `core/log_tail.hpp` 新增 `logLineLimitForIndex(index)`：`120 → 240 → 60 → 120`；主机单测 120/240/60/120。
- `LogActivity`：
  - `loadLogFile()` 从最后 32KB 扩大为最后 64KB 读取，再 `tailLines(chunk, logLineLimitForIndex(lineLimitIndex_))`；
  - 新增 `log-lines` RowButton「行数上限：120 行」（log-refresh 之后、正文之前，可聚焦/触摸，IconLabel chevron）；
  - A/触摸循环 120→240→60→120，更新 label 文本，重新读文件并保持当前过滤级别；
  - 日志 `Log lines changed to 240`；
  - 副标题改为通用「last-run.log · 用于问题排查」，避免行数上限变化后文案过期。
- Eden fixtures 回放：
  - 日志刷新后程序聚焦 `log-lines` 并 A；
  - `Log lines changed to 240`、`PASS log lines -> 240`；
  - B 返回「我的」，继续全部旧回归；
  - `test_eden.ps1` 新增日志/PASS 断言。

## 验证

- 主机单测通过：logLineLimitForIndex + tailLines/filterLogLines 等全部核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `823ECA7EB8C45B078EC60E93ABC00E1DD4FD8D3FCFEB7D21E7D761114D949D25`.
- Eden fixtures：`build-logs/v0.4/02/20261220-133350-217/`
  - `Log lines changed to 240`、`PASS log lines -> 240`；
  - 日志过滤/导出/刷新与全部旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：日志搜索/自动刷新/自动滚动到底；其它设置页（账号/网络代理/下载/规则管理）；播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
