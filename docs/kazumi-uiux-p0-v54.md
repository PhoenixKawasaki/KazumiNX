# Kazumi UI/UX v54：回退 Material You 大圆角（Switch 真机反馈）

真机反馈：24px 大圆角在 Switch 720p UI 上不合适。因此恢复色卡、选项框（RowButton/设置行/日志操作行）、封面卡片与焦点 highlight 的原始圆角；保留 v52 的 4dp spacing 与 16×20/12×16 等间距布局及 Switch 色卡。

## 恢复的圆角

| 控件 | 恢复后 |
|---|---:|
| RowButton（主 UI / 设置入口） | 16px |
| Bangumi 列表卡 | 16px |
| Poster 卡 | 16px |
| 封面图圆角 | 10px |
| PlayerSettings 相关行 | 16px |
| LogActivity 操作行 | 14px |
| 对应 highlight/cursor 圆角 | 与控件一致（16/14） |
| Suggestion/Icon chip | 20px（原值，未变） |

- `core/ui_material.hpp` 新增并令测试锁定：`switchCardRadius=16`、`switchLogRowRadius=14`、`switchCoverRadius=10`。
- 原 Material You expressive shape token 保留作记录，但不再应用到真实控件。
- 保留 v52 spacing tokens 与行/芯片 padding、Switch/Borealis 深浅色/OLED/强调色 tokens 不变。
- 主 UI 日志更新为 `... shape=16/14/10 (Switch baseline); colors=Switch`，回放断言同步更新。

## 验证

- `build_host.sh`：通过（token 断言 16/14/10）。
- `test_eden.ps1 -Feature 05 -Runs 1 -Covers`：通过。
  - 证据：`build-logs/v0.4/05/20261220-154516-693/`
  - 恢复后的 layout token 日志反复出现（主题重建后一致）；
  - 全部旧回归、`mpv shutdown done`、`Navigation passed. Texture errors: 0`。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,032,061 B，SHA-256
  `3BCCDE9F7C1E83AF054DE2BF38EA403E68BDFA0899E7BA05B4305033B748EEF9`。
- MTP 本次检查未连接，新包尚未部署。
