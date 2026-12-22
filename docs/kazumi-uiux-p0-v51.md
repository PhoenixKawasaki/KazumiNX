# Kazumi UI/UX 交互整改 v51：中低优先级缺陷（第一批）

继续处理上一轮审计的中低优先级问题；本轮聚焦可低风险闭环的交互反馈与可靠性。

## 修复

### 中优先级

1. **固定弹幕源不再死路：改为优先源 + 自动回退**
   - `DanmakuSourceRegistry::orderForMode(sources, mode)` 不再是只返回单一源：mode1/2 将对应源排在第一位，其余源依次跟随；原 auto 保持原序。
   - 设置文案由「固定弹弹play / 中转」改为「优先主源 / 优先中转源；选中源失败会自动回退」。
   - 主机单测新增 `orderForMode`（mode2 先将 Fake2 排首位，mode0 原序不变）。
2. **音量长按重复（中 #8 partial）**
   - 播放器 Volume + / Volume - 的 `registerAction` 开启 `allowRepeating=true`；按住方向键持续 ±5%/步。
   - Eden 回放新增重复事件调用（`onControllerButtonPressed(..., true)`）并断言 `PASS player volume repeat`。
3. **跳过片头/片尾有可见反馈**
   - 自动触发 skip 时设置 2 秒 notice：OSD 显示 `Skip intro: Ns` / `Skip outro: Ns`；不再只有日志。
   - applied 标记与 0.2s/末尾边界逻辑不变。
4. **日志页状态反馈与可读性**
   - 新增 `log-status` 状态行：显示当前过滤后行数/上限；导出成功显示「已导出 N 字节到 last-log-export.txt」，失败显示「导出失败，请检查存储空间」。
   - 日志追加 `Log status lines=N limit=M` 与 `Log export status bytes=N`。
   - 日志页每次重新读取/过滤后 `brls::sync` 自动滚动到底部（最新日志可见）。
   - 主机单测新增 `logLineCount`。
5. **评论显示评分**
   - 已解析的 `rate>0` 现在在评论行尾追加 `· 8分`（仍只读、最多加载 total，不额外请求）。

### 低优先级

6. **历史删除 `×` 改为 Material Icons close**
   - `ui_icons.hpp` 新增 `kClose=0xE5CD` + UTF-8 单测；`makeIconSuggestionChip` 复用 IconLabel 绘制 close 图标，替代原字符 `×`，保持触摸/焦点。
   - 图标与 RowButton/追番/内容卡进一步统一。

## 验证

- 主机单测通过：`orderForMode`、`logLineCount`、close 码点、既有全部核心测试。
- Eden fixtures：`build-logs/v0.4/02/20261220-145407-644/`
  - `PASS player volume repeat`
  - `Log status lines=120 limit=120` 等、`Log export status bytes=8833`
  - `mpv shutdown done`、`Navigation passed. Texture errors: 0`
  - 全部旧回归继续通过（v50 搜索重排、Dialog 确认、主题焦点、评论 more 等）。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,032,061 B，SHA-256
  `DD544798EE2C5181622E4F11CC8087C749338FCB7E81EA28AE633E041288D21B`.
- MTP 本次检查未连接，本包尚未部署。

## 仍未处理（后续中低项）

- 播放器设置实时预览、音量滑条/触摸百分比（当前长按可调但仍是步进）。
- 跳过片头/片尾真实媒体端到端、自动下一集、按集记忆。
- 搜索第三+条件/任意多选、快速切换筛选的请求去抖。
- 通用 Toast/Snackbar、空态/错误态重试按钮与插画。
- 触摸音量/亮度手势、双击快进、长按倍速。
- 全站无障碍语义、剩余图标、全部 typography token、其它设置子页/账号/代理/下载/规则/评论互动。
