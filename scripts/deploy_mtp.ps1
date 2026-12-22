# 免互动 MTP 部署：把 build-switch/KazumiNX.nro 以版本化文件名写入 Switch SD。
#
# 用法（Windows PowerShell 5.1 或 PowerShell 7 均可）：
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\deploy_mtp.ps1
#
# 旧版脚本先 InvokeVerb('delete') 再 CopyHere 同名文件。Windows/MTP 在删除或
# 同名替换时会弹确认，需要人工按 Enter，且后台自动化会一直挂起。
# 新策略：不删除、不覆盖，始终用新的版本化文件名（例如 KazumiNX-0.9.0.nro）
# 直接 CopyHere；目标名不存在就不存在任何确认框。Sphaira/hbmenu 读取 NACP，
# 显示标题 KazumiNX、版本（如 0.9.0）和 CMake 中的贡献者署名，可区分旧构建。
# 旧版本文件保留在SD上，可在Sphaira里手动清理，或另行明确选择删除。

$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$src = Join-Path $root 'build-switch\KazumiNX.nro'
if (-not (Test-Path $src)) { Write-Output "MISSING: $src (先跑 scripts/build_switch.sh)"; exit 1 }
$srcSize = (Get-Item $src).Length
$cmake = Get-Content (Join-Path $root 'CMakeLists.txt') -Encoding UTF8 -Raw
if ($cmake -notmatch 'project\(KazumiNX\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
    throw 'Cannot read KazumiNX semantic version from CMakeLists.txt'
}
$version = $Matches[1]
if ($cmake -notmatch 'set\(KAZUMI_AUTHOR\s+"([^"]+)"\)') {
    throw 'Cannot read KazumiNX author from CMakeLists.txt'
}
$author = $Matches[1]
Write-Output ("source: " + $src + "  " + [math]::Round($srcSize / 1MB, 2) + " MB  version=" + $version)

function Get-SwitchFolder {
    param([string[]]$Path)   # 例如 @('SD Card','switch')
    $shell = New-Object -ComObject Shell.Application
    # hbmenu 的 MTP responder 通常显示为 "Nintendo Switch"；Atmosphère
    # 系统 MTP 可能显示为 "MTP USB Device"，且 SD 卡段名带序号（"1: SD Card"）。
    $normalize = { param($n) ($n -replace '^\d+:\s*','').Trim() }
    $device = $null
    $sdItem = $null
    foreach ($cand in @($shell.NameSpace(17).Items())) {
        try {
            $cf = $cand.GetFolder
            if (-not $cf) { continue }
            $sd = $cf.Items() | Where-Object { (& $normalize $_.Name) -eq 'SD Card' } | Select-Object -First 1
            if ($sd) { $device = $cand; $sdItem = $sd; break }
        } catch { }
    }
    if (-not $device -or -not $sdItem) {
        throw "找不到 Switch MTP 的 SD Card（Switch 上打开 MTP 并连接 USB）"
    }
    $folder = $sdItem.GetFolder
    $Path = @($Path | Select-Object -Skip 1)
    foreach ($seg in $Path) {
        $item = $folder.Items() | Where-Object { (& $normalize $_.Name) -eq $seg } | Select-Object -First 1
        if (-not $item) { throw "找不到路径段: $seg" }
        $folder = $item.GetFolder
    }
    return $folder
}

$switchFolder = Get-SwitchFolder @('SD Card', 'switch')

# 永不复用已有名字：版本号命名首项，若同版本已经部署过则追加 -r2/-r3 避免任何
# Windows/MTP替换确认。目标名冲突检查也在轮询前，因此不会有半成品冲突。
$existingNames = @($switchFolder.Items() | ForEach-Object { $_.Name })
$targetName = "KazumiNX-$version.nro"
$suffix = 2
while ($existingNames -contains $targetName) {
    $targetName = "KazumiNX-$version-r$suffix.nro"
    $suffix++
}

# CopyHere 只接受本地文件并保留 basename，因此先复制到临时目录的版本化文件名。
$stageDir = Join-Path ([IO.Path]::GetTempPath()) 'KazumiNX-mtp-stage'
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
$staged = Join-Path $stageDir $targetName
Copy-Item -LiteralPath $src -Destination $staged -Force
$stagedInfo = Get-Item -LiteralPath $staged
$stagedHash = (Get-FileHash -LiteralPath $staged -Algorithm SHA256).Hash
Write-Output ("stage: " + $staged + "  " + $stagedInfo.Length + " bytes  SHA256=" + $stagedHash)

# FOF_SILENT(4) | FOF_NOCONFIRMATION(0x10) | FOF_NOCONFIRMMKDIR(0x200) | FOF_NOERRORUI(0x400)
$copyFlags = 0x4 -bor 0x10 -bor 0x200 -bor 0x400
Write-Output ("copying as " + $targetName + " ...")
$switchFolder.CopyHere($staged, $copyFlags)

# MTP拷贝由Explorer异步执行；保持STA消息泵（Windows PowerShell 5.1）并轮询。
for ($i = 0; $i -lt 240; $i++) {
    Start-Sleep -Milliseconds 500
    try { [System.Windows.Forms.Application]::DoEvents() } catch { }
    $new = @($switchFolder.Items() | Where-Object { $_.Name -eq $targetName }) | Select-Object -First 1
    if ($new) {
        $sz = [int64]$new.ExtendedProperty('System.Size')
        if ($sz -eq $srcSize) {
            Write-Output ("OK: " + $targetName + "  " + $sz + " bytes")
            Write-Output ("NACP: title=KazumiNX version=" + $version + " author=" + $author)
            Write-Output "note: old versioned files were intentionally left untouched (no delete/replace prompt)."
            exit 0
        }
        if (($i % 10) -eq 0) { Write-Output ("  ... " + $targetName + " " + $sz + "/" + $srcSize) }
    }
}
Write-Output ("COPY TIMEOUT: " + $targetName)
exit 2
