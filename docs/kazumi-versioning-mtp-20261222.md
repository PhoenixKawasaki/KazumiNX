# 0.9.0 版本规范、Sphaira NACP 元数据、免 Enter MTP 部署（2026-12-22 02:59）

## 1. 版本规范

- 预览期统一 `0.MINOR.PATCH`，公开包不再显示 `-alpha.1` 等后缀。
- 当前正式版本：**0.9.0**；标题：**KazumiNX**；作者：**phoenixkawasaki**。
- 规则与0.4→0.9的交付波次表见 `docs/versioning.md`。MINOR按完整可感知改进行波次递增，PATCH用于同波修补。
- `CMakeLists.txt`：`project(KazumiNX VERSION 0.9.0 ...)`，`KAZUMI_DISPLAY_VERSION=${PROJECT_VERSION}`，`KAZUMI_AUTHOR=phoenixkawasaki`。
- NACP创建命令改为：
  `nacptool --create KazumiNX phoenixkawasaki 0.9.0 build-switch/KazumiNX.nacp`
- 自动检查生成NACP：
  - 标题UTF-8在偏移`0x000`起为`KazumiNX`
  - 作者UTF-8在`0x200`起为`phoenixkawasaki`
  - 版本串`0.9.0`在NACP内存在，且旧alpha显示版本不再写入
  - 各语言槽位重复相同title/author。
- 正式包/关于页与Sphaira读取同一NACP来源；fixtures与replay仍使用同一版本但文件名带后缀，不冒充正式发布。

## 2. 免按 Enter 的 MTP部署修复

### 根因

旧`deploy_mtp.ps1`先`InvokeVerb('delete')`删旧同名NRO再`CopyHere`同名文件。Windows/MTP的删除/同名替换可能弹确认，需要人工按Enter；无人确认时旧文件仍在，CopyHere等待、脚本长期挂起。另一问题是脚本无BOM，Windows PowerShell5.1读中文报解析错误。

### 新脚本

`scripts/deploy_mtp.ps1`已改为UTF-8 BOM（Windows PowerShell5.1解析验证通过），策略：

1. 从CMakeLists读取`0.9.0`。
2. **不删除、不覆盖**。目标名`KazumiNX-<version>.nro`；如该版本文件名已存在，自动选`-r2`,`-r3`…直到不存在冲突。
3. 将本地release复制到临时目录的同名stage文件，并计算SHA-256显示。
4. `CopyHere` flags `0x4|0x10|0x200|0x400`（silent/no confirmation/no mkdir confirmation/no error UI）。
5. 轮询期间`Application.DoEvents()`保持STA消息泵，等待精确目标名出现且大小等于本地字节数。
6. 旧的无版本文件或旧版本文件保留，不触发删除确认；Sphaira可按NACP版本区分。旧包可由用户在Sphaira中手动清理。

### 实际结果（无需人工Enter）

在MTP可见时使用 Windows PowerShell5.1 实际执行：
```
powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts\deploy_mtp.ps1
source ... build-switch\KazumiNX.nro ... version=0.9.0
copying as KazumiNX-0.9.0.nro ...
OK: KazumiNX-0.9.0.nro 38393017 bytes
NACP: title=KazumiNX version=0.9.0 author=phoenixkawasaki
DEPLOY_EXIT=0
```
- 本次无人工按Enter，工具一次返回成功。
- SD卡回读：`KazumiNX-0.9.0.nro` 38,393,017 B，SHA-256 **`CF15137CBD9CE5BE83B32AB187A9295B4AC0620793C0CD11AA7020930B843B28`**，与本地release完全相同。
- 设备仍保留旧`KazumiNX.nro`（上一DF1E build）；新0.9.0包为单独版本化文件，可在Sphaira选择0.9.0。旧文件不影响运行新包。

## 3. 验证与最终产物

- Host：**100% passed**。
- Fixtures（0.9.0包）：`build-logs/v0.4/16/20261222-025525-140`
  - **80 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**。
- 最终文件：

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,393,017** | **`CF15137CBD9CE5BE83B32AB187A9295B4AC0620793C0CD11AA7020930B843B28`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,222,137 | `0C4DBE6CBA03AC6C4CAC8B0762B719EE52AEE38CDE213D7538F391298C914976` |
| `build-switch/KazumiNX-replay.nro` | 38,466,745 | `B267712928482633C8F0228D6ABE4A8AF11BE81C26976108E933227A285E7372` |

- 回读副本：`build-logs/p16-versioning-20261222/device-readback/KazumiNX-0.9.0.nro`。
- 新包已部署并回读确认；旧`KazumiNX.nro`仍在SD，因此用户启动时需在Sphaira选择版本**0.9.0**的新条目。
