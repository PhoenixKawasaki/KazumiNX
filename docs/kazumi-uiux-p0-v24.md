# Kazumi UI/UX P0 落地 v24：播放与弹幕设置页

目标：把已持久化的播放器/弹幕偏好从只有手柄快捷动作，提升为「我的 → 播放与弹幕设置」可见、可触摸的设置页，开始补齐 P0 设置子页。

## 实现

- 新增 `PlayerSettingsActivity`（`src/pages/player_settings_activity.hpp/.cpp`，加入 CMake `KazumiNX` 源列表）：
  - `ScrollingFrame + AppletFrame` 标题「播放与弹幕设置」，支持 B 返回；
  - 顶部当前值摘要：`当前：音量 100% · 静音 关 · 弹幕 100% / 1.0x / 100%`；
  - 7 个可聚焦/可触摸 RowButton：
    - `ps-volume-down` 音量 -5%
    - `ps-volume-up` 音量 +5%
    - `ps-mute` 静音：关/开
    - `ps-opacity` 弹幕透明度：100% / 70% / 40% 循环
    - `ps-speed` 弹幕速度：1.0x / 1.3x / 0.7x 循环
    - `ps-font` 弹幕字号：100% / 125% / 80% 循环
    - 每项修改立即 `LocalStore::savePlayerPreferences`，摘要/标签同步刷新，下次播放器读取；
    - 音量用 `clampVolumePercent`，弹幕档位复用 `player_math.hpp` 的 helper，不引入第二套状态。
  - 日志 `Player settings opened`、`Player settings mute on/off` 等。
- 「我的」页：
  - 新增第 4 个分组 **播放与弹幕**（`settingsSectionCount=4`，标题顺序 外观 / 网络与图片 / 播放与弹幕 / 应用）；
  - 分组内新增 `player-settings` RowButton「播放与弹幕设置」，A/触摸 push `PlayerSettingsActivity`；
  - `ui_layout.hpp` 主机单测同步更新为 4 个分组和标题。
- Eden fixtures 回放：
  - 原「我的」页 image-accel 三档恢复后 DOWN → `player-settings` A → `Player settings opened`；
  - 程序聚焦 `ps-mute`，A 两次：`Player settings mute on` → `PASS player settings mute on` → `Player settings mute off` → `PASS player settings mute off`，保持默认偏好不污染后续播放器测试；
  - B 返回「我的」，再 B 回侧栏，继续原有 20 次肩键/主题/网格/详情/搜索全回归；
  - `test_eden.ps1` 新增 settings section 四段日志、`Player settings opened`、mute 日志与 PASS 断言。

## 验证

- 主机单测通过：`settingsSectionCount=4` 与 0..3 标题断言，原有全部核心测试通过。
- Switch 发布包：`build-switch/KazumiNX.nro` 29,888,701 B，SHA-256
  `DAC8B71F7A413A476EBDC01EDD8E7F3590B120093CCB3A3C91ABA77BD4C44E6A`.
- Eden fixtures：`build-logs/v0.4/02/20261220-112926-729/`
  - `Player settings opened`；
  - `Player settings mute on/off`、`PASS player settings mute on/off`；
  - `Settings sections rendered: 外观 / 网络与图片 / 播放与弹幕 / 应用`；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：账号/网络代理/下载管理/规则管理/日志页，弹幕显示区域/源/发送，播放器亮度/锁定/字幕音轨/清晰度/跳过时间等；新页仅覆盖已落地的播放器/弹幕偏好，不含新 mpv 能力。真机未验收。
