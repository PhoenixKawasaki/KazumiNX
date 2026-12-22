# Kazumi UI/UX P0 落地 v41：运行日志导出

目标：运行日志页在级别过滤之外增加“导出当前筛选日志”，把当前（全部/警告+错误/仅错误）内容写到 SD，用于排障。

## 实现

- `LogActivity` 顶部在 `log-filter` 后新增 `log-export` RowButton「导出当前筛选日志」：
  - 可聚焦/可触摸，右 chevron 用 Material Icons `IconLabel`；
  - A/触摸：`payload = filterLogLines(rawLog_, filterIndex_)`（空则写「当前级别没有日志。」）；
  - 写入 `sdmc:/switch/KazumiNX/last-log-export.txt`（binary/trunc），关闭文件；
  - 成功日志 `Log exported bytes=N level=M`；失败日志 `Log export failed path=...`；
  - 导出内容跟随当前日志级别选择；不改变日志页显示/焦点顺序（filter 之后是 export）。
- 复用主机单测覆盖的 `filterLogLines`（0/1/2 级）作为导出 payload，不另起过滤口径。
- Eden fixtures 回放：
  - 日志页过滤循环回到 all 后，程序聚焦 `log-export`；
  - A：`Log exported bytes=8828 level=0`、`PASS log export`；
  - 脚本启动清 `last-log-export.txt`，结束后断言文件存在且非空；
  - B 返回「我的」，继续全部旧回归。
- `test_eden.ps1` 新增 `Log exported bytes=`、PASS 与导出文件存在/大小 >0 断言。

## 验证

- 主机单测通过：`filterLogLines` 三级别断言、`tailLines` 等全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,892,797 B，SHA-256
  `C49C3BCBA135729758A410BB59D037BB83DCBEE0A9E9C634AF6B336BBEB603B9`.
- Eden fixtures：`build-logs/v0.4/02/20261220-132300-966/`
  - `Log exported bytes=8828 level=0`、`PASS log export`；
  - 日志过滤 warn/error/all 与全部旧回归继续通过；
  - `mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：日志搜索/实时刷新/更多行数/导出文件名选择；其它设置页（账号/网络代理/下载/规则管理）；播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
