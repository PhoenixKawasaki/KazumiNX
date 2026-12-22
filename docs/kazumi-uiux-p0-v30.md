# Kazumi UI/UX P0 落地 v30：恢复默认播放器设置

目标：给「播放与弹幕设置」页增加一键恢复默认偏好，避免用户逐项循环回默认；同时验证重置会落盘并在下一次播放器打开时生效。

## 实现

- `PlayerSettingsActivity` 新增 `ps-reset` RowButton「恢复默认设置」：
  - 副标题列明默认：音量 100% / 不静音 / 弹幕 100% · 1.0x · 100% · 区域 75% / 亮度 100%；
  - A/触摸触发把 `PlayerPreferences{}`（默认结构）传给已保存的 `change()` 路径：`LocalStore::savePlayerPreferences` 立即写 `store.json`、刷新摘要/所有可更新标签；
  - 日志 `Player settings reset to defaults`。
- 重置范围：volume / muted / danmakuOpacity / danmakuSpeed / danmakuFontScale / danmakuArea / brightness；不动收藏、观看历史、搜索偏好。
- 主机单测扩展：`savePlayerPreferences(PlayerPreferences{})` 后 `playerPreferences()` 各项默认断言（volume100、muted=false、opacity1、speed1、font1、area0.75、brightness1）及已有 roundtrip 继续通过。

## Eden fixtures 回放

- 设置页亮度循环返回 100 后，程序滚动聚焦 `ps-volume-down`；
- A：音量 100→95，日志 `Player settings volume 95`，`PASS player settings volume -> 95`；
- 滚动聚焦 `ps-reset`；A：恢复默认，日志 `Player settings reset to defaults`，`PASS player settings reset to defaults`；
- 返回「我的」→ 侧栏 → 继续剩余旧回归；
- 重置后的 store 读写：`store.json.playerPrefs` 为默认值（之后搜索等流程继续保持默认，`danmakuSpeed=1.0`，volume100，area0.75，brightness1.0）；
- 之前播放器流程仍验证过 `PASS persisted danmaku speed 1.3`（写入 1.3 的持久化路径）；设置页重置会把最终值恢复默认，因此结束后的 store 断言改为默认值。
- script 同步更新最终 store 断言为重置后的默认值，并新增重置日志/volume/PASS 断言。

## 验证

- 主机单测通过：默认值重置断言 + 全部既有核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `B6E42323725AAE307C86E48506E578C45F41EFBF02014C9018D23EA6C619095D`.
- Eden fixtures：`build-logs/v0.4/02/20261220-121642-597/`
  - `Player settings volume 95`、`Player settings reset to defaults` 与两条 PASS；
  - 先前 `PASS persisted danmaku speed 1.3` 继续通过；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：其它设置页（账号/网络代理/下载/规则/日志）、播放器锁定/字幕音轨/清晰度/跳过时间、弹幕发送/源切换、搜索 BottomSheet/图片搜索/建议等。真机未验收。
