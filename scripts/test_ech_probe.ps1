# 在 Eden 中运行 ECH 阶段1 探针，读取 sdmc 日志并断言关键结果。
# 用法：./scripts/test_ech_probe.ps1 [-Package build-ech-probe/KazumiNX-ech-probe.nro]
param(
    [string]$Package = 'build-ech-probe/KazumiNX-ech-probe.nro',
    [int]$TimeoutSec = 120
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$exe = Join-Path $root 'Eden/eden-cli.exe'
$packagePath = (Resolve-Path (Join-Path $root $Package)).Path
$appLog = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/ech-probe.log'
$edenLog = Join-Path $env:APPDATA 'eden/log/eden_log.txt'
if (Get-Process -Name eden,eden-cli -ErrorAction SilentlyContinue) {
    throw 'Close the existing Eden session before starting the test.'
}
$out = (New-Item -ItemType Directory -Path (Join-Path $root "build-logs/ech-probe/$(Get-Date -Format 'yyyyMMdd-HHmmss')")).FullName
Write-Output "Run -> $out"
(Get-FileHash $packagePath).Hash | Set-Content "$out/sha256.txt"
if (Test-Path $appLog) { Remove-Item $appLog -Force }

$proc = Start-Process -FilePath $exe -ArgumentList ('"' + $packagePath + '"') -PassThru -RedirectStandardOutput "$out/stdout.log" -RedirectStandardError "$out/stderr.log"
$deadline = (Get-Date).AddSeconds($TimeoutSec)
$done = $false
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 500
    if (Test-Path $appLog) {
        $log = Get-Content $appLog -Raw -ErrorAction SilentlyContinue
        # summary 即视为完成（PROBE DONE 在等待循环前写出；个别 Eden 环境会停在退出路径）
        if ($log -match 'PROBE DONE|=== summary:') { $done = $true; break }
    }
    if ($proc.HasExited) { $done = $true; break }
}
if (!$proc.HasExited) { Stop-Process -Id $proc.Id -Force }
if (Test-Path $edenLog) { Copy-Item $edenLog "$out/eden.log" }
if (!$done) { throw "Probe did not finish within ${TimeoutSec}s, see $out" }
Copy-Item $appLog "$out/ech-probe.log" -ErrorAction SilentlyContinue

$log = Get-Content "$out/ech-probe.log" -Raw
$log -split "`n" | Where-Object { $_ -match '\[PASS\]|\[FAIL\]|=== summary|RNG path|ECL:' }

if ($log -notmatch '\[PASS\] entropy') { throw 'entropy self-test failed, see ech-probe.log' }
if ($log -notmatch '\[PASS\] sanity-alidns') { throw 'sanity TLS handshake failed — Eden bsd TLS path broken, see ech-probe.log' }
if ($log -notmatch '\[PASS\] ech-trace-lain') { throw 'ECH trace failed — handshake did not pass GFW, see ech-probe.log' }
if ($log -notmatch '\[PASS\] ech-cover-lain') { throw 'ECH cover download failed, see ech-probe.log' }
if ($log -notmatch '\[PASS\] plain-control') { throw 'plain-SNI control did not fail as expected, see ech-probe.log' }
Write-Output 'ECH probe stage 1: all checks passed.'
