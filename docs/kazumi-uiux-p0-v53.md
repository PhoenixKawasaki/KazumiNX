# Kazumi UI/UX v53：实测 bug 修复（播放久自动变暗 / 触摸滑动后手柄上翻跳过第一行）

## Bug 1：播放视频时间长了屏幕自动变暗

### 根因

- 播放器没有告知 Switch 系统当前处于媒体播放；Switch 的用户空闲检测会在长时间无 HID 输入后自动降低屏幕亮度（随后 auto-sleep）。视频播放本身不产生 HID 输入，所以长视频会被 OS 当成空闲。

### 修复

- `src/pages/player_activity.cpp`：
  - Switch 构建引入 `<switch.h>`；
  - PlayerActivity `onContentAvailable` 调 `appletSetMediaPlaybackState(true)`，尝试系统媒体会话标记；
  - 析构时调 `appletSetMediaPlaybackState(false)` 恢复。
  - Eden 返回 `rc=0x5f59`（模拟器未实现该命令），因此增加**兜底活跃上报**：`appletReportUserIsActive()`（libnx 文档：等同用户 HID 输入，重置空闲检测/屏幕变暗/auto-sleep 计时）。
  - 首帧立刻上报一次；随后 `updateOsd` 的 250ms 计时器在**非暂停**状态下每 10 秒调用一次 `appletReportUserIsActive()`，重置屏幕变暗计时。暂停时不强制常亮。
  - 日志：`Media playback state on/off rc=...`、`Media idle keepalive rc=...`。
  - 兜底上报在 Eden 实测 `rc=0x0`（成功），并在 10 秒后出现第二次 keepalive；真实 Switch 同时得到媒体会话状态 + 周期性用户活跃上报双重保护。

## Bug 2：手指滑动番剧列表后，用手柄 cursor 向上翻会跳过第一行

### 根因

- Borealis `ScrollingFrame` 在触摸->手柄切换后通过 `getDefaultFocus()` 选择焦点；
- NATURAL 行为下 `findTopMostFocusableView()` 原先要求焦点控件**完全**位于视口内，若触摸滚动后第一行顶部只露出一部分，会循环用 `getNextFocus(DOWN)` 跳过它，落到第二行；于是第一次向上翻直接跳过第一行。

### 修复

- `third_party/borealis/library/lib/views/scrolling_frame.cpp::findTopMostFocusableView()`：
  - 将 `while (!focusCheck->getFrame().inscribed(frame))` 改为只在**候选完全位于视口上方**（`getMaxY() <= frame.getMinY()`）时向下一个候选前进；
  - 部分可见的顶部第一行现在会被保留为焦点目标，不再被跳过。
- Eden 回归（fixtures）：
  - 读取 `subject-902` 的 frame，计算使第一行顶部被视口裁掉部分（+50px）的 `contentOffsetY`；
  - 将焦点置为 `ScrollingFrame`（模拟触摸滑动手势后 Borealis 让滚动框获得焦点的状态）；
  - 调用 `ScrollingFrame::getDefaultFocus()` 模拟 touch→gamepad 切换的焦点选择并 `giveFocus`；
  - 断言焦点仍在第一行范围内 `subject-902..906`，日志 `PASS touch-scroll up keeps first row -> subject-904`（修复前会落到下一行 907+）。

## 验证

- `build_host.sh`：全部核心主机测试通过。
- `test_eden.ps1 -Feature 05 -Runs 1 -Covers`：最严格 Feature 05 全部通过。
  - 证据：`build-logs/v0.4/05/20261220-152712-569/`
  - `Media playback state on rc=0x5f59` / `off rc=0x5f59` / `Media idle keepalive fallback enabled`；
  - `Media idle keepalive rc=0x0` 出现至少 2 次（首帧 + 10 秒周期）；
  - `[Replay] PASS touch-scroll up keeps first row -> brls::Box (id="subject-904")`；
  - 全旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,032,061 B，SHA-256
  `75EAD03EE80870411E679876BCF6422196F332D38682F9226EDCBF2529B9CEE0`。
- MTP 本次检查未连接，新包尚未部署；需要连接 Switch 后部署并在真机确认长时间播放亮度与手柄焦点行为。
