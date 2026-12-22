# KazumiNX v0.9.2：ZL/ZR首次自动重复间隔修复 + 部署（2026-12-22 05:40）

## 自主推进

检查Borealis实际重复机制后发现：任何按键初始触发后约**250ms**才发第一次repeat，而上一版`handleSeekInput`把“同方向间隔>220ms”当成新的独立按下。因此长按ZL/ZR第一次repeat会重置计时并再次执行离散±10s，导致选中拖动启动延后到约700ms，且目标跳两次。

修复：同向间隔阈值220→**300ms**，把250ms首次repeat仍视为同一次长按；只有停按>240ms由OSD timer释放提交。新的时间线：

- t=0：离散±10/±5 seek。
- t≈250ms：首次repeat仍属于同一次长按（不再重复离散跳）。
- t≈420ms后：进入选中圆点拖拽，18→120时间秒/真实秒加速。
- 停止输入>240ms：只提交一次最终绝对seek。

版本PATCH递增 **0.9.1 → 0.9.2**；NACP作者/标题不变：`KazumiNX / 0.9.2 / phoenixkawasaki`。`docs/versioning.md`与README更新。

## 验证与最终包

- Host：**100% passed**。
- Fixtures：`build-logs/v0.4/18/20261222-053633-644`，**80 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**。
- 产物：

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,397,113** | **`B1B8F84C798A21E8EFA9422F204BD2378AD9CDF372963E3F86DCEDB58BCF9047`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,222,137 | `2512D8B2EF6303151226DF645F042F4F0B4B6A57976B37A0EDD967DDD9D22688` |
| `build-switch/KazumiNX-replay.nro` | 38,466,745 | `9A3F153B2D88609897D353F3794F56EDF45E273B47B5A6B6B8DB890F3CE2FB52` |

## MTP部署

修复后的免交互脚本第三次成功，Windows PowerShell5.1、无人工Enter：

```
version=0.9.2
copying as KazumiNX-0.9.2.nro ...
OK: KazumiNX-0.9.2.nro 38397113 bytes
DEPLOY_EXIT=0
```

SD卡回读`KazumiNX-0.9.2.nro` SHA-256=`B1B8F84C…`与本地一致。SD上同时保留旧无版本、0.9.0、0.9.1、0.9.2；Sphaira中选择 **0.9.2**。回读副本：`build-logs/p18-v092-20261222/device-readback/KazumiNX-0.9.2.nro`。

仍待实际手柄确认：ZL/ZR/←/→长按进入拖拽后的加速手感与释放位置（自动fixtures覆盖普通按键映射；该计时bug由代码/Borealis重复间隔分析修正）。
