# 硬件受限档第一次实测：Eden Handheld + Accurate + 4 CPU/低优先级（2026-12-21 17:48）

## 结论摘要

**有效受限档下，最终 fixtures 包仍 77 PASS / 0 FAIL / 纹理0 / mpv shutdown done；最终 release 在受限 GUI 下正常显示并实际加载 3072×3024 emoji atlas。**

这证明该功能在当前“受限 Eden”档没有暴露新的功能问题。它**不是 Switch 等价性能验收**：主要功能回归主要是 sleep/导航，进程平均只用了约0.56个逻辑核心；GPU没有降到 Switch Maxwell 能力，进程私有内存5.7GB也不代表应用在Switch上的内存需求。

## 1. 真正生效的约束

### 1.1 Eden 客机/渲染配置

同时写入 Eden 的 `qt-config.ini`（GUI）和 `sdl2-config.ini`（eden-cli），并把相应 `\default` 改为 false。只改 value 不改 default 会被 Eden 视为默认项，这是第一次尝试未真正生效的原因。

最终 Eden 自己的日志确认：

| 项目 | 生效值 |
|---|---|
| 主体模式 | `System.use_docked_mode: Handheld` |
| CPU 精度 | `Cpu.cpu_accuracy: Accurate` |
| CPU unsafe optimizations | 关闭 `cpuopt_unsafe_*`（host_mmu / unfuse_fma / reduce_fp_error / ignore_standard_fpcr / inaccurate_nan / fastmem_check / ignore_global_monitor） |
| GPU 精度 | raw `gpu_accuracy=2`；Eden own log `Renderer.gpu_accuracy: High`；界面底部状态显示 `ACCURATE` |
| 异步 GPU 模拟 | `Renderer.use_asynchronous_gpu_emulation: false` |
| GPU fast time | raw `fast_gpu_time=0` / log `Normal` |
| 内存同步 | `Renderer.sync_memory_operations: true` |
| 强制最高频率 | `force_max_clock: false` |
| 分辨率缩放 | raw `resolution_setup=3` / log `Res1X`；底部 `Scale: 1x` |
| 速度限制 | 100% 正常时间，不靠 speed hack/时间膨胀 |
| CPU 多核 | use_multi_core=true，保持多核 |

界面实际显示：`VULKAN ACCURATE HANDHELD BILINEAR NO AA VOLUME: 100% Scale: 1x`。  
截图：`docs/hardware-limited-20261221/handheld_accurate_release.png`。

### 1.2 宿主进程级硬件限制

- 运行进程（wrapper及其 Eden 子进程）的 `ProcessorAffinity=15`，即 **仅4个逻辑CPU / 宿主24逻辑CPU**。
- `PriorityClass=BelowNormal`。
- 每0.5秒采样 `eden-cli` 的 affinity、优先级、WS、Private、CPU时间，见 `constrained-process-samples.csv`。
- 没有降低GPU功耗/频率、没有限制GPU显存，也没有给整个系统制造CPU/GPU竞争；所以GPU侧仍是 RTX 5090 Laptop（Eden log）而不是Switch级。
- 没有设置硬内存上限：Eden宿主自身 baseline 已经~5GB，硬压到Switch可用RAM量级只会先压死模拟器/JIT，不能测出应用真实预算。这里改为监控峰值。

## 2. 自动化回归结果

命令封装：`build-logs/p07-hardware-limited-20261221/run-constrained-fixtures.ps1`。最终有效运行目录：

`build-logs/v0.4/07/20261221-174824-907`

- 被测 fixture 包 SHA-256：`88176569D2D923E1280D6274D6F27C1AEDCC3B1BD365C52C72E28A95DECC6145`（与最终 fixtures 包一致）
- 结果：**77 PASS / 0 FAIL**
- `mpv shutdown done`，`Navigation passed. Texture errors: 0`
- wrapper wall time：**174.08 s**
- 应用日志首末时间跨度：**169.203 s**
- 未约束的相同最终包/相同77项基线（`build-logs/v0.4/05/20261221-171822-821`）：**169.3 s**
- 只做4CPU affinity/BelowNormal、但未真正应用Handheld/Accurate的对照：**169.313 s**

结论：对这套测试，真正限制后时间几乎不变（约+0或小于测量分辨率），没有解释为“性能没问题”；这反映回归以定时等待/输入/UI扫描为主，不是CPU/GPU饱和压力。

### 进程采样

- PID 16696，328个采样点（每0.5s）
- 全部样本：`affinityMask=15`，`priorityClass=BelowNormal`；启动阶段线程数较低，运行后最高83线程
- Peak Working Set：**4,516.2 MiB**
- Peak Private Bytes：**5,710.4 MiB**
- Eden-cli累计CPU时间（结束样本）：**97.031 s**
- 平均CPU占用约 **97.0/174.1=0.56 个逻辑核心**，即4核配额平均只用到约14%
- 内存/线程为宿主 Eden 总体，包含 JIT、Vulkan 驱动、缓存等，**不能当作 KazumiNX guest 自身占用**。

## 3. 受限 GUI / emoji atlas smoke

用最终 release D38… 启动 Eden GUI，并在同样4 CPU affinity+BelowNormal下运行：

- Eden 日志：Handheld、CPU Accurate、GPU High、asyncGPU off、sync memory true、Host CPU Threads4（affinity生效）。
- 界面底部：`VULKAN ACCURATE HANDHELD ... Scale: 1x`，显示 `60 FPS / Frame 16.66 ms`（当前场景瞬时读数，不代表长时P95）。
- 随后用最终 fixtures 的 Emoji Lab在同样限制下实际加载大 atlas并显示所有单码点/复合emoji/对齐/截断/换行/滚动/Button，画面完整无缺图。截图 `handheld_accurate_emoji_lab.png`；底部同样 `ACCURATE HANDHELD`、`60 FPS / 16.67 ms`。
- GUI进程一次采样：affinity15、BelowNormal、WS≈4513 MiB、Private≈5763 MiB、89线程。
- 未进行长时间持续压力，所以只能说明“大atlas加载+页面正常”，不能作为持续帧率/带宽结论。

## 4. 尝试过程中的非产品失败（保留作记录）

1. 用 Windows PowerShell5.1 调 wrapper 时，脚本UTF8无BOM中文被错读，`日常`变`鏃ュ父`，日志断言报 `Search sort regression failed`；应用本身已跑完77项且无崩溃。改用 PowerShell7正确。不是硬件限制/应用bug。
2. 最初只改 `qt-config.ini`：headless `eden-cli` 用 `sdl2-config.ini`，实际仅CPU affinity生效。
3. 只改value不改 `\default=false`：Eden仍使用默认配置并写回。修正后GUI日志及底部状态确认真正生效。
4. 一次离线自动测试误留 `start_emoji_lab.txt` 导致fixture自动输入暂停并超时；清除后重跑正常。
5. 以上无效尝试均未作为通过证据，只把最终正确受限的 `v0.4/07/20261221-174824-907` 单列为结果。

## 5. 与真机能力差异 / 后续建议

- Handheld模式只调整客机profile/渲染目标，不把所有GPU负载降到Tegra X1的Maxwell 256 CUDA/共享LPDDR4水平；Vulkan驱动仍NVIDIA RTX 5090 Laptop。
- 4个宿主逻辑CPU ≠ 4个Cortex-A57；指令吞吐、内存带宽、缓存、调度都不同；BelowNormal只在有争抢时影响。
- Host Eden private5.7GB ≠ Switch4GB总RAM；真正要回答3072×3024纹理+44.3MiB RGBA atlas是否压垮Switch，只能真机或可能的严格tile内存模型。
- 这档适合作为后续PR/版本的“低配正确性烟雾档”：能够发现高精度同步/Handheld下崩溃、竞态、路径问题；从本次看未发现。
- 要做真正压力还需要：GPU功耗/频率封顶或较弱GPU档、CPU持续背景压测、长时间（如30min）密集弹幕/大atlas滚动、帧时间分位数与真Switch基线。当前不会把本结果写成“Switch性能通过”。

## 证据文件

- `docs/hardware-limited-20261221/handheld_accurate_release.png` — 最终release，底部状态 ACCURATE HANDHELD
- `docs/hardware-limited-20261221/handheld_accurate_emoji_lab.png` — 受限下大atlas与emoji验收页，60FPS瞬时读数
- `docs/hardware-limited-20261221/results.txt` — 数值摘要
- `docs/hardware-limited-20261221/constrained-process-samples.csv` — 328点进程采样
- `docs/hardware-limited-20261221/wrapper-summary.txt`、`constrained-test-output.txt`、`constrained-run.log` — 自动回归结果
- Eden原始配置备份仅保存在 `build-logs/p07-hardware-limited-20261221/*.original.ini`（含本机敏感内容，不放入docs/zip）；测试后已从备份恢复qt/sdl配置和AppData，停止Eden，恢复最终release包D38E54DF…。
