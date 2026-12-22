# Kazumi UI/UX P0 落地 v42：运行日志刷新

目标：运行日志页可手动重新读取 last-run.log，无需退出重进页面；保持当前级别过滤。

## 实现

- `LogActivity` 抽出 `loadLogFile()`：每次清空后从 `sdmc:/switch/KazumiNX/last-run.log` 读取最后 32KB → `tailLines(...,120)`；空回退「暂无日志内容。」。
- 新增 `log-refresh` RowButton「刷新日志」（filter/export 之后，可聚焦/触摸，右 chevron Material Icons）：
  - A/触摸：`loadLogFile()` → `refreshLogBody()` 重读并保持当前 `filterIndex_`（全部/警告+错误/仅错误）；
  - 日志 `Log refreshed bytes=N level=M`；
  - 空文件回退与原有过滤空结果提示保持不变。
- Eden fixtures 回放：
  - 日志导出后，程序聚焦 `log-refresh` 并 A；
  - 日志 `Log refreshed bytes=8608 level=0`、`PASS log refresh`；
  - B 返回「我的」，继续全部旧回归；
  - `test_eden.ps1` 新增 `Log refreshed bytes=` 与 PASS 断言。
- 刷新复用主机单测覆盖的 `tailLines` / `filterLogLines`。

## 验证

- 主机单测通过：`tailLines` / `filterLogLines` 等全部核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `D8D5FDBCFDD9B2906A858ADEE56E3A4995650D750EF2F5AE3FBF95B6B4457708`.
- Eden fixtures：`build-logs/v0.4/02/20261220-132831-193/`
  - `Log refreshed bytes=8608 level=0`、`PASS log refresh`；
  - 日志过滤/导出与全部旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：日志自动滚动到底部/搜索/更多行数；其它设置页（账号/网络代理/下载/规则管理）；播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
