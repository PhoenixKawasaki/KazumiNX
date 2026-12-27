# KazumiNX

Kazumi 内容结构参考 + Windows Metro 直角磁贴风格的 Nintendo Switch 自制播放器/番剧客户端。

- 当前版本：**0.14.3**（0.x.x 规则见 `docs/versioning.md`）
- 作者：**Kazumi contributors / Animeko contributors / PhoenixKawasaki**（Sphaira/hbmenu NACP 可见）
- 当前正式包：`build-switch/KazumiNX.nro`
- 源项目：Kazumi — https://github.com/Predidit/Kazumi
- 参考项目：Animeko — https://github.com/open-ani/ani；wiliwili — https://github.com/xfangfang/wiliwili

## 构建与验证

```bash
bash scripts/build_host.sh                 # 主机单测
bash scripts/build_switch.sh --fixtures    # 离线回放包
bash scripts/build_switch.sh --replay      # 真实网络回放包
bash scripts/build_switch.sh               # 正式发布包
```

Eden fixtures 回归（PowerShell 7）：

```powershell
pwsh scripts/test_eden.ps1 -Package build-switch/KazumiNX-fixtures.nro -Feature 21 -Runs 1 -Covers
```

## MTP部署

在Switch hbmenu打开MTP并连接USB后，用Windows PowerShell 5.1或PowerShell 7：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/deploy_mtp.ps1
```

脚本按版本上传到新的 `KazumiNX-<version>.nro`，不删除/覆盖旧文件，因此无需人工按Enter。旧版本可保留并在Sphaira中选择带目标版本的新条目，或手动清理。

## 目录

- `src/` — 应用源码（Borealis/C++）
- `third_party/borealis/` — 本地裁剪的 UI 框架
- `scripts/` — 构建/测试/MTP部署
- `docs/` — 版本、设计、验收与修复记录
- `build-switch/` — 最终 NRO 与 NACP
