# Pull KazumiNX logs + newest crash reports from the Switch SD card over MTP.
$ErrorActionPreference = 'Continue'
$shell = New-Object -ComObject Shell.Application
$dev = $shell.NameSpace(17).Items() | Where-Object { $_.Name -eq 'Nintendo Switch' } | Select-Object -First 1
if (-not $dev) { Write-Output 'DEVICE GONE (open MTP on the Switch first)'; exit 1 }
$sd = ($dev.GetFolder.Items() | Where-Object { $_.Name -eq 'SD Card' } | Select-Object -First 1).GetFolder

$out = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\build-logs'))
New-Item -ItemType Directory -Force -Path $out | Out-Null
$destNs = (New-Object -ComObject Shell.Application).NameSpace($out)

function Navigate($folder, $parts) {
  foreach ($p in $parts) {
    $it = $folder.Items() | Where-Object { $_.Name -eq $p } | Select-Object -First 1
    if (-not $it) { return $null }
    $folder = $it.GetFolder
  }
  return $folder
}

$appDir = Navigate $sd @('switch','KazumiNX')
if ($appDir) {
  Write-Output '=== switch/KazumiNX ==='
  foreach ($i in $appDir.Items()) {
    $destNs.CopyHere($i, 0x14)
    Start-Sleep -Milliseconds 600
    Write-Output ('  pulled: ' + $i.Name)
  }
} else { Write-Output 'switch/KazumiNX not found' }

$cr = Navigate $sd @('atmosphere','crash_reports')
if ($cr) {
  Write-Output '=== atmosphere/crash_reports (newest 2) ==='
  $rows = @()
  foreach ($i in $cr.Items()) { $rows += [pscustomobject]@{ Name = $i.Name; Date = $i.ExtendedProperty('System.DateModified') } }
  $newest = $rows | Sort-Object Date -Descending | Select-Object -First 2
  foreach ($r in $newest) {
    $it = $cr.Items() | Where-Object { $_.Name -eq $r.Name } | Select-Object -First 1
    if ($it) {
      $destNs.CopyHere($it, 0x14)
      Start-Sleep -Milliseconds 900
      Write-Output ('  pulled: ' + $r.Name)
    }
  }
}
Write-Output ('saved under: ' + $out)
