# Run a replay build. The regular Switch package never issues scripted input.
param(
    [string]$Package = 'build-switch/KazumiNX-replay.nro',
    [ValidateRange(1, 20)][int]$Runs = 1,
    [ValidatePattern('^[0-9]{2}$')][string]$Feature = '00',
    [switch]$Covers  # 封面编译开关开启时才断言封面加载证据
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$exe = Join-Path $root 'Eden/eden-cli.exe'
$packagePath = (Resolve-Path (Join-Path $root $Package)).Path
$appLog = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/last-run.log'
$edenLog = Join-Path $env:APPDATA 'eden/log/eden_log.txt'
if (Get-Process -Name eden,eden-cli -ErrorAction SilentlyContinue) {
    throw 'Close the existing Eden session before starting the test.'
}
foreach ($run in 1..$Runs) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $out = (New-Item -ItemType Directory -Path (Join-Path $root "build-logs/v0.4/$Feature/$stamp")).FullName
    Write-Output "Run $run -> $out"
    (Get-FileHash $packagePath).Hash | Set-Content "$out/sha256.txt"
    if (Test-Path $appLog) { Copy-Item $appLog "$out/previous.log" }
    $started = [DateTime]::UtcNow
    $startSearch = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/start_search.txt'
    $storePath = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/store.json'
    $settingsPath = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/settings.json'
    $profilesIndexPath = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/profiles.json'
    $profilesDir = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/profiles'
    $oledPath = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/oled.txt'
    $accentPath = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/accent.txt'
    $themePath = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/theme.txt'
    $exportPath = Join-Path $env:APPDATA 'eden/sdmc/switch/KazumiNX/last-log-export.txt'
    if ($Package -like '*-fixtures.nro') {
        [IO.File]::WriteAllText($startSearch, '日常', [Text.UTF8Encoding]::new($false))
        # Deterministic player prefs for the fixture replay (it leaves speed=1.3
        # at the end to verify persistence).
        if (Test-Path $storePath) { Remove-Item -LiteralPath $storePath -Force }
        if (Test-Path $settingsPath) { Remove-Item -LiteralPath $settingsPath -Force }
        if (Test-Path $profilesIndexPath) { Remove-Item -LiteralPath $profilesIndexPath -Force }
        if (Test-Path $profilesDir) { Remove-Item -LiteralPath $profilesDir -Recurse -Force }
        if (Test-Path $oledPath) { Remove-Item -LiteralPath $oledPath -Force }
        if (Test-Path $accentPath) { Remove-Item -LiteralPath $accentPath -Force }
        # Start every replay from the default adaptive theme so the first A
        # press deterministically switches to the opposite appearance.
        if (Test-Path $themePath) { Remove-Item -LiteralPath $themePath -Force }
        if (Test-Path $exportPath) { Remove-Item -LiteralPath $exportPath -Force }
    } elseif (Test-Path $startSearch) {
        Remove-Item -LiteralPath $startSearch -Force
    }
    $proc = Start-Process -FilePath $exe -ArgumentList ('"' + $packagePath + '"') -PassThru -RedirectStandardOutput "$out/stdout.log" -RedirectStandardError "$out/stderr.log"
    # Player-volume/OSD regressions involve a real mpv shutdown after App::quit;
    # keep extra headroom over the normal ~90s replay so teardown can finish.
    $exited = $proc.WaitForExit(240000)
    if (Test-Path $edenLog) { Copy-Item $edenLog "$out/eden.log" }
    if (!(Test-Path $appLog) -or (Get-Item $appLog).LastWriteTimeUtc -lt $started) {
        throw "No fresh application log in run $run"
    }
    Copy-Item $appLog "$out/last-run.log"
    $log = Get-Content "$out/last-run.log" -Raw
    $log -split "`n" | Where-Object { $_ -match '\[Replay\]|Detail opened|Bangumi .*failed' }
    if (!$exited) { throw "Eden timed out (PID $($proc.Id)), inspect the window" }
    $opened = [regex]::Match($log, 'Detail opened (subject-\d+)')
    $restored = [regex]::Match($log, '\[Replay\] PASS restored .*"(subject-\d+)"')
    # PS 5.1 偶发在 HasExited=true 时读 ExitCode 得到 null（2026-12-14 ECH 档验收时两次复现，
    # 同一包手动运行 exit code=0）—— null 视为未获取，交由日志断言判定真实失败。
    $exitCode = $null
    if ($proc.HasExited) { $exitCode = $proc.ExitCode }
    if (($null -ne $exitCode -and $exitCode -ne 0) -or !$opened.Success -or !$restored.Success -or
        $opened.Groups[1].Value -ne $restored.Groups[1].Value -or
        $log -match '\[Replay\] FAIL|std::terminate') {
        throw "Replay failed (exit $exitCode hasExited=$($proc.HasExited)), see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($opened.Groups[1].Value -ne 'subject-902' -or
         $log -notmatch '(?s)empty trending list.*retry 1.*HTTP 503.*retry 2.*Detail opened subject-902')) {
        throw "Offline scenarios did not run in order, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch 'AutoSearch selected rule=mgnacg .*score=100 roads=1') {
        throw "Automatic source selection did not pick the exact-title fixture (mgnacg), see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch "Popular tag '日常' loaded 2 items" -or
         $log -notmatch '\[Replay\] PASS popular tag filter')) {
        throw "Popular tag filter regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Detail tags subject=950 loaded 2 items' -or
         $log -notmatch '\[Replay\] PASS detail tags')) {
        throw "Detail tags regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Detail infobox subject=950 loaded 3 fields' -or
         $log -notmatch '\[Replay\] PASS detail infobox')) {
        throw "Detail infobox regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Detail characters subject=950 loaded 2 items' -or
         $log -notmatch '\[Replay\] PASS detail characters')) {
        throw "Detail characters regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Detail relations subject=950 loaded 2 items' -or
         $log -notmatch '\[Replay\] PASS detail relations')) {
        throw "Detail relations regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Detail relation tile opened subject=960' -or
         $log -notmatch 'Detail opened subject-960' -or
         $log -notmatch '\[Replay\] PASS clickable relation tile -> subject-960' -or
         $log -notmatch '\[Replay\] PASS relation detail back restores tile focus')) {
        throw "Clickable relation tile regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Detail comments subject=950 loaded 2 items total=4' -or
         $log -notmatch '\[Replay\] PASS detail comments' -or
         $log -notmatch 'Detail comments more subject=950 offset=2 loaded 4 total=4' -or
         $log -notmatch '\[Replay\] PASS detail comments more')) {
        throw "Detail comments regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch "Bangumi search '日常' sort=heat ok: 2 items" -or
         $log -notmatch '\[Replay\] PASS search sort -> heat')) {
        throw "Search sort regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search filter summary: none' -or
         $log -notmatch 'Search filter summary: 排序 热度')) {
        throw "Search filter summary regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch "Bangumi search '日常' sort=heat ok: 2 items \(page got 2\) minScore=7.5 maxScore=9.0 yearFrom=2020 yearTo=2024 rankMax=1000" -or
         $log -notmatch 'Search rank range changed to 100.1000' -or
         $log -notmatch '\[Replay\] PASS search numeric ranges -> score7.5-9.0 year2020-2024 rank100-1000')) {
        throw "Search numeric range regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search weekday changed to 周一' -or
         $log -notmatch 'weekday=1' -or
         $log -notmatch '\[Replay\] PASS search weekday -> 周一')) {
        throw "Search weekday filter regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Trending load more offset=70 got=2 total=72' -or
         $log -notmatch '\[Replay\] PASS trending load more')) {
        throw "Trending load more regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Trending back to top' -or
         $log -notmatch '\[Replay\] PASS trending back to top')) {
        throw "Trending back-to-top regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Episode view mode list' -or
         $log -notmatch '\[Replay\] PASS episode list view')) {
        throw "Episode list view regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Player opened subject=902 ep=1' -or
         $log -notmatch 'Player volume 95' -or
         $log -notmatch 'Player volume 100' -or
         $log -notmatch '\[Replay\] PASS player volume repeat' -or
         $log -notmatch '\[Replay\] PASS player exit')) {
        throw "Player volume regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Player mute on' -or
         $log -notmatch 'Player mute off' -or
         $log -notmatch '\[Replay\] PASS player mute on' -or
         $log -notmatch '\[Replay\] PASS player mute off')) {
        throw "Player mute regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Danmaku opacity 70' -or
         $log -notmatch 'Danmaku opacity 40' -or
         $log -notmatch 'Danmaku opacity 100' -or
         $log -notmatch '\[Replay\] PASS danmaku opacity -> 70' -or
         $log -notmatch '\[Replay\] PASS danmaku opacity -> 40' -or
         $log -notmatch '\[Replay\] PASS danmaku opacity -> 100')) {
        throw "Danmaku opacity regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Danmaku speed 1\.3' -or
         $log -notmatch 'Danmaku speed 0\.7' -or
         $log -notmatch 'Danmaku speed 1\.0' -or
         $log -notmatch '\[Replay\] PASS danmaku speed -> 1\.3' -or
         $log -notmatch '\[Replay\] PASS danmaku speed -> 0\.7' -or
         $log -notmatch '\[Replay\] PASS danmaku speed -> 1\.0')) {
        throw "Danmaku speed regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Danmaku font 1\.25' -or
         $log -notmatch 'Danmaku font 0\.80' -or
         $log -notmatch 'Danmaku font 1\.00' -or
         $log -notmatch '\[Replay\] PASS danmaku font -> 1\.25' -or
         $log -notmatch '\[Replay\] PASS danmaku font -> 0\.80' -or
         $log -notmatch '\[Replay\] PASS danmaku font -> 1\.00')) {
        throw "Danmaku font regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch '\[Replay\] PASS persisted danmaku speed 1\.3')) {
        throw "Player preference persistence replay failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search prefs loaded sort=match minScore=0\.0 maxScore=0\.0 yearFrom=0 yearTo=0 rankMin=0 rankMax=0 weekday=0')) {
        throw "Search preference defaults not loaded, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search history removed: 日常' -or
         $log -notmatch '\[Replay\] PASS search history single delete' -or
         $log -notmatch 'Search history cleared: 0 items' -or
         $log -notmatch '\[Replay\] PASS search history clear')) {
        throw "Search history clear regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search tag changed to 日常' -or
         $log -notmatch 'weekday=1 tag=日常' -or
         $log -notmatch '\[Replay\] PASS search tag -> 日常')) {
        throw "Search tag filter regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search tag2 changed to 原创' -or
         $log -notmatch 'tag=日常 tag2=原创' -or
         $log -notmatch '\[Replay\] PASS search tag2 -> 原创')) {
        throw "Search second tag filter regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search weekday2 changed to 周二' -or
         $log -notmatch 'weekday2=2' -or
         $log -notmatch '\[Replay\] PASS search weekday2 -> 周二')) {
        throw "Search second weekday regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Search filters reset: sort=heat minScore=7\.5 maxScore=9\.0 yearFrom=2020 yearTo=2024 rankMax=1000 rankMin=100 weekday=1 weekday2=2 tag=日常 tag2=原创' -or
         $log -notmatch 'Search filters reset to defaults' -or
         $log -notmatch '\[Replay\] PASS search filters reset')) {
        throw "Search filters reset regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Settings sections rendered: 外观 / 网络与图片 / 播放与弹幕 / 应用' -or
         $log -notmatch 'Player settings opened' -or
         $log -notmatch 'Player settings mute on' -or
         $log -notmatch 'Player settings mute off' -or
         $log -notmatch '\[Replay\] PASS player settings mute' -or
         $log -notmatch 'Player settings area 50' -or
         $log -notmatch 'Player settings area 25' -or
         $log -notmatch 'Player settings area 100' -or
         $log -notmatch 'Player settings area 75' -or
         $log -notmatch '\[Replay\] PASS player settings area -> 50' -or
         $log -notmatch '\[Replay\] PASS player settings area -> 25' -or
         $log -notmatch '\[Replay\] PASS player settings area -> 100' -or
         $log -notmatch '\[Replay\] PASS player settings area -> 75' -or
         $log -notmatch 'Player settings danmaku source mode 1' -or
         $log -notmatch 'Player settings danmaku source mode 2' -or
         $log -notmatch 'Player settings danmaku source mode 0' -or
         $log -notmatch '\[Replay\] PASS player settings danmaku source -> 1' -or
         $log -notmatch '\[Replay\] PASS player settings danmaku source -> 2' -or
         $log -notmatch '\[Replay\] PASS player settings danmaku source -> 0' -or
         $log -notmatch 'Player settings skip outro 30' -or
         $log -notmatch 'Player settings skip outro 60' -or
         $log -notmatch 'Player settings skip outro 0' -or
         $log -notmatch '\[Replay\] PASS player settings skip outro -> 30' -or
         $log -notmatch '\[Replay\] PASS player settings skip outro -> 60' -or
         $log -notmatch '\[Replay\] PASS player settings skip outro -> 0' -or
         $log -notmatch 'Player settings reset to defaults' -or
         $log -notmatch '\[Replay\] PASS player settings reset to defaults')) {
        throw "Settings section headings regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch 'typography headline=30 title=19 body=16 label=15') {
        throw "Typography token regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch 'Material Icons font loaded=1') {
        throw "Material Icons font loading failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch 'Emoji font loaded=1') {
        throw "Bundled Noto Emoji fallback loading failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch 'Color emoji atlas loaded=1') {
        throw "Bundled color emoji atlas loading failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Log page opened bytes=' -or
         $log -notmatch '\[Replay\] PASS log page opened' -or
         $log -notmatch 'Log filter changed to warn' -or
         $log -notmatch 'Log filter changed to error' -or
         $log -notmatch 'Log filter changed to all' -or
         $log -notmatch '\[Replay\] PASS log filter warn' -or
         $log -notmatch '\[Replay\] PASS log filter error' -or
         $log -notmatch '\[Replay\] PASS log filter all')) {
        throw "App log page regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Log exported bytes=' -or
         $log -notmatch 'Log export status bytes=\d+' -or
         $log -notmatch 'Log status lines=' -or
         $log -notmatch '\[Replay\] PASS log export' -or
         $log -notmatch 'Log refreshed bytes=' -or
         $log -notmatch '\[Replay\] PASS log refresh' -or
         $log -notmatch 'Log lines changed to 240' -or
         $log -notmatch '\[Replay\] PASS log lines -> 240')) {
        throw "App log export regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro') {
        if (!(Test-Path $exportPath) -or (Get-Item $exportPath).Length -le 0) {
            throw "Exported log file missing or empty, see $exportPath"
        }
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Detail favorite on' -or
         $log -notmatch 'Detail favorite off' -or
         $log -notmatch '\[Replay\] PASS detail favorite on' -or
         $log -notmatch '\[Replay\] PASS detail favorite off')) {
        throw "Detail favorite icon toggle regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch 'Responsive poster grid width=\d+ columns=(3|5|6)') {
        throw "Responsive poster grid regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch 'Metro tile layout: sharp corners=0 spacing=4/8/12/16/24/32; colors=Switch default light/dark') {
        throw "Metro tile layout token regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch '\[Replay\] PASS touch-scroll up keeps first row') {
        throw "Touch-scroll gamepad focus regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Media playback state on' -or
         $log -notmatch 'Media playback state off' -or
         $log -notmatch 'Media idle keepalive rc=')) {
        throw "Media playback idle suppression regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ([regex]::Matches($log, 'Media idle keepalive rc=0x0').Count -lt 2)) {
        throw "Media playback periodic idle keepalive did not repeat, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'Trending touch load more' -or
         $log -notmatch '\[Replay\] PASS trending touch load more')) {
        throw "Trending touch load-more regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and
        ($log -notmatch 'OLED mode on' -or $log -notmatch 'OLED mode off' -or
         $log -notmatch '\[Replay\] PASS oled mode on' -or
         $log -notmatch '\[Replay\] PASS oled mode restored off')) {
        throw "OLED pure-black mode regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro') {
        if (!(Test-Path $oledPath) -or (Get-Content $oledPath -Raw).Trim() -ne '0') {
            throw "OLED preference was not restored off, see $oledPath"
        }
    }
    if ($Package -like '*-fixtures.nro' -and
        $log -notmatch '\[Replay\] PASS switch default accent only') {
        throw "Switch default accent regression failed, see $out"
    }
    if ($Package -like '*-fixtures.nro' -and (Test-Path $accentPath)) {
        throw "Retired accent override file should not be recreated, see $accentPath"
    }
    if ($Package -like '*-fixtures.nro') {
        if (!(Test-Path $settingsPath)) { throw "settings.json missing after fixture run" }
        if (!(Test-Path $profilesIndexPath)) { throw "profiles.json missing after fixture run" }
        if (!(Test-Path $profilesDir)) { throw "profiles directory missing after fixture run" }
        $settingsObj = Get-Content $settingsPath -Raw | ConvertFrom-Json
        $prefs = $settingsObj.playerPrefs
        if ($null -eq $prefs -or [math]::Abs([double]$prefs.danmakuSpeed - 1.0) -gt 0.001) {
            throw "Player preference reset defaults failed (danmakuSpeed), see $settingsPath"
        }
        if ([math]::Abs([double]$prefs.danmakuArea - 0.75) -gt 0.001) {
            throw "Player preference persistence failed (danmakuArea), see $settingsPath"
        }
        if ([math]::Abs([double]$prefs.brightness - 1.0) -gt 0.001) {
            throw "Player preference persistence failed (brightness), see $settingsPath"
        }
        if ([math]::Abs([double]$prefs.volume - 100.0) -gt 0.001) {
            throw "Player preference persistence failed (volume), see $settingsPath"
        }
        $sp = $settingsObj.searchPrefs
        if ($null -eq $sp -or $sp.sort -ne 'match' -or
            -not [string]::IsNullOrEmpty($sp.tag) -or
            -not [string]::IsNullOrEmpty($sp.tag2) -or
            [math]::Abs([double]$sp.minScore) -gt 0.001 -or
            [int]$sp.year -ne 0 -or [int]$sp.rankMax -ne 0 -or
            [int]$sp.rankMin -ne 0 -or
            [int]$sp.weekday -ne 0 -or [int]$sp.weekday2 -ne 0) {
            throw "Search preference reset defaults failed, see $settingsPath"
        }
        $indexObj = Get-Content $profilesIndexPath -Raw | ConvertFrom-Json
        $profileIds = @($indexObj.profiles | ForEach-Object { [string]$_.id })
        $profileId = [string]$indexObj.lastUsed
        if ([string]::IsNullOrWhiteSpace($profileId)) {
            $profileId = if ($profileIds.Count -eq 1) { $profileIds[0] } else { 'default' }
        }
        if ($profileIds -notcontains $profileId) {
            throw "profiles.json does not contain the active profile '$profileId', see $profilesIndexPath"
        }
        $profileStores = @(Get-ChildItem -LiteralPath $profilesDir -Recurse -Filter 'store.json' -File -ErrorAction SilentlyContinue)
        if ($profileStores.Count -lt 1) {
            throw "No profiles/<id>/store.json found after fixture run, see $profilesDir"
        }
        $profileStorePath = Join-Path (Join-Path $profilesDir $profileId) 'store.json'
        if (!(Test-Path $profileStorePath)) {
            throw "Active profile store missing after fixture run, see $profileStorePath"
        }
        $profileObj = Get-Content $profileStorePath -Raw | ConvertFrom-Json
        if (@($profileObj.searchHistory).Count -ne 0) {
            throw "Search history was not cleared in the active profile store, see $profileStorePath"
        }
    }
    $errors = [regex]::Matches($log, 'Cannot set texture: 0').Count
    Write-Output "Navigation passed. Texture errors: $errors"
    if ([int]$Feature -ge 2 -and $errors) { throw "Texture failure, see $out" }
    if ([int]$Feature -ge 4 -and $log -notmatch 'PASS 20 shoulder switches') {
        throw "Shoulder button sequence incomplete, see $out"
    }
    if ([int]$Feature -ge 5 -and
        ($log -notmatch 'Theme mode [012]' -or $log -notmatch 'PASS theme and poster grid')) {
        throw "Theme or poster grid test incomplete, see $out"
    }
    if ($Covers -and [int]$Feature -ge 2 -and $Package -like '*-fixtures.nro' -and
        ($log -notmatch 'ImageLoader failed url=fixture:bad' -or
         $log -notmatch 'Cover skipped after view change')) {
        throw "Missing bad image or stale response evidence, see $out"
    }
}
if ($Package -like '*-fixtures.nro' -and (Test-Path $startSearch)) {
    Remove-Item -LiteralPath $startSearch -Force
}
