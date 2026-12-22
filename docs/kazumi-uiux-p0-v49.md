# Kazumi UI/UX P0 落地 v49：跳过片头/片尾时间设置

目标：补播放器「跳过片头/片尾时间」设置（关 / 90秒或30秒 / 60秒），持久化并在每次播放开始时最多自动跳一次；同时用纯逻辑单测验证边界。

## 实现

- `core/player_math.hpp`：
  - `skipIntroSecondsForIndex`：0 / 90 / 60 循环；
  - `skipOutroSecondsForIndex`：0 / 30 / 60 循环；
  - `shouldSkipIntro(position,duration,skip,alreadyApplied)`：必须未应用、skip>0、时长 > skip+1、pos≥0.2 且 pos<skip；
  - `shouldSkipOutro(position,duration,skip,alreadyApplied)`：未应用、skip>0、时长 > skip+1、pos>0 且 duration-pos≤skip。
  - 主机单测循环值与 true/false 边界。
- `PlayerPreferences` 新增 `skipIntroSec` / `skipOutroSec`（默认0，clamp0..600），`store.json.playerPrefs` 保存/读取；主机 roundtrip 更新。
- `PlayerSettingsActivity`：
  - 新增 `ps-skip-intro` RowButton「跳过片头：关/90秒/60秒」；
  - 新增 `ps-skip-outro` RowButton「跳过片尾：关/30秒/60秒」；
  - A/触摸循环对应值，立即保存并刷新 label；
  - 日志 `Player settings skip intro 90`、`skip outro 30` 等；恢复默认归零。
- `PlayerActivity`：
  - 进入播放器加载 skipIntroSec_/skipOutroSec_，每次播放重置 applied 标记；
  - `updateOsd` 每次状态更新先检查 `shouldSkipIntro/outro`；
  - 片头满足条件：`seekAbsolute(skipIntroSec_)`，日志 `Player skip intro to N`，本次播放不再重复；
  - 片尾满足条件：`seekAbsolute(st.duration)`，日志 `Player skip outro Ns before end`，本次播放不再重复；
  - `savePlayerPreferences` 同时保存这两个设置。
- Eden fixtures 回放：
  - 设置页弹幕源循环恢复 auto 后，聚焦 `ps-skip-intro` A×3：90→60→0，三条 PASS；
  - 聚焦 `ps-skip-outro` A×3：30→60→0，三条 PASS；
  - 再继续 volume 95 → reset defaults 与全部旧回归；
  - 脚本新增 12 条 skip 日志/PASS 断言。
- 说明：fixture 的媒体 URL 快速失败，无 duration/timePos 进度，因此自动跳过实际触发由 `shouldSkip*` 主机单测覆盖；Eden 验证设置 UI/持久化/默认关闭回放。

## 验证

- 主机单测通过：skip intro/outro 循环、shouldSkip 边界、prefs roundtrip/default 及全部旧核心测试。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,027,965 B，SHA-256
  `123D5E79AD5E1466EC7D28A0B0AA685D94A82E2ACAA9D58269DD5AEDF8735703`.
- Eden fixtures：`build-logs/v0.4/02/20261220-142851-495/`
  - intro 90/60/0、outro 30/60/0 的设置日志与 PASS；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- MTP 本次检查未连接，本包尚未部署。
- 未完成：自动跳过在真实媒体上的端到端回放、用户临时关闭一次/按集记忆；播放器锁定/字幕音轨/清晰度、其它 P0/P1。真机未验收。
