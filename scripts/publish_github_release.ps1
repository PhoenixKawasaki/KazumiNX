# Rebuild the clean source archive and replace an existing GitHub Release's
# assets in place. No version bump, no manual zip, no tokens in this script.
# Requires GitHub credentials already available to git credential fill.
param(
    [string]$Repository = 'PhoenixKawasaki/KazumiNX',
    [string]$Version = '',
    [switch]$CreateIfMissing
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
if (-not $Version) {
    $cmake = Get-Content (Join-Path $root 'CMakeLists.txt') -Encoding UTF8 -Raw
    if ($cmake -notmatch 'project\(KazumiNX\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') { throw 'Cannot read version from CMakeLists.txt' }
    $Version = $Matches[1]
}
$kv = @{}
$cred = "protocol=https`nhost=github.com`n`n" | git credential fill 2>$null
$cred | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { $kv[$Matches[1]] = $Matches[2] } }
if (-not $kv['password']) { throw 'No GitHub credential in Git Credential Manager' }
$headers = @{ 'Authorization' = "Bearer $($kv['password'])"; 'User-Agent' = 'KazumiNX-release-publisher'; 'X-GitHub-Api-Version' = '2022-11-28'; 'Accept' = 'application/vnd.github+json' }
$api = "https://api.github.com/repos/$Repository"
$tag = "v$Version"
$release = $null
try { $release = Invoke-RestMethod "$api/releases/tags/$tag" -Headers $headers -TimeoutSec 30 } catch { }
if (-not $release) {
    if (-not $CreateIfMissing) { throw "Release $tag does not exist. Use -CreateIfMissing for a first release." }
    $sha = (Invoke-RestMethod "$api/git/ref/heads/main" -Headers $headers -TimeoutSec 30).object.sha
    $body = @{ tag_name = $tag; target_commitish = $sha; name = "KazumiNX $tag"; draft = $false; prerelease = $false; make_latest = 'true' } | ConvertTo-Json -Compress
    $release = Invoke-RestMethod -Method Post -Uri "$api/releases" -Headers $headers -ContentType 'application/json' -Body $body -TimeoutSec 60
}
$work = Join-Path $root "build-logs\publish-assets\$tag"
$stage = Join-Path $work "KazumiNX-$tag"
$zip = Join-Path $work "KazumiNX-$tag-source.zip"
if (Test-Path $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage, (Join-Path $stage 'third_party'), (Join-Path $stage 'docs') | Out-Null
foreach ($name in 'CMakeLists.txt', 'README.md', '.gitignore', 'src', 'tests', 'scripts') {
    Copy-Item -LiteralPath (Join-Path $root $name) -Destination $stage -Recurse -Force
}
# Preserve edits made directly on the GitHub README.
try {
    $rr = Invoke-RestMethod "$api/contents/README.md?ref=main" -Headers $headers -TimeoutSec 30
    if ($rr.content) {
        $remoteReadme = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String(($rr.content -replace '\s', '')))
        [IO.File]::WriteAllText((Join-Path $stage 'README.md'), $remoteReadme, [Text.UTF8Encoding]::new($false))
    }
} catch { Write-Warning 'Could not read remote README; using local README in source archive.' }
# Keep the original repository license even if this checkout predates it.
try {
    $lic = Invoke-RestMethod "$api/contents/LICENSE?ref=main" -Headers $headers -TimeoutSec 30
    if ($lic.content) {
        $licText = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String(($lic.content -replace '\s', '')))
        [IO.File]::WriteAllText((Join-Path $stage 'LICENSE'), $licText, [Text.UTF8Encoding]::new($false))
    }
} catch { if (Test-Path (Join-Path $root 'LICENSE')) { Copy-Item (Join-Path $root 'LICENSE') (Join-Path $stage 'LICENSE') -Force } }
Copy-Item -LiteralPath (Join-Path $root 'third_party\opencc') -Destination (Join-Path $stage 'third_party') -Recurse -Force
robocopy (Join-Path $root 'third_party\borealis') (Join-Path $stage 'third_party\borealis') /E /XD .git /XF .git /NFL /NDL /NJH /NJS /NP | Out-Null
$gitPointer = Join-Path $stage 'third_party\borealis\.git'
if (Test-Path $gitPointer -PathType Leaf) { Remove-Item -LiteralPath $gitPointer -Force }
Get-ChildItem -LiteralPath (Join-Path $root 'docs') -Filter '*.md' -File | Copy-Item -Destination (Join-Path $stage 'docs') -Force
# Never publish generated build folders, credentials, emulator dirs or temporary editors.
Get-ChildItem -LiteralPath $stage -Recurse -Force -Directory | Where-Object { $_.Name -like '*.tmpdir' -or $_.Name -eq '.git' } | Remove-Item -Recurse -Force
tar.exe -a -c -f $zip -C $work "KazumiNX-$tag"
if ($LASTEXITCODE -ne 0) { throw 'tar.exe failed to create source archive' }
$nro = Join-Path $root 'build-switch\KazumiNX.nro'
if (-not (Test-Path $nro)) { throw 'Missing build-switch/KazumiNX.nro; run scripts/build_switch.sh first.' }
Write-Output ("Keeping existing release id={0} tag={1}; replacing assets only." -f $release.id, $tag)
foreach ($old in @($release.assets)) {
    if ($old.name -in @("KazumiNX-$tag.nro", "KazumiNX-$tag-source.zip")) {
        Write-Output "Removing old asset $($old.name)"
        Invoke-RestMethod -Method Delete -Uri "$api/releases/assets/$($old.id)" -Headers $headers -TimeoutSec 60
    }
}
$uploads = @(
    @{ Path = $nro; Name = "KazumiNX-$tag.nro"; Type = 'application/octet-stream' },
    @{ Path = $zip; Name = "KazumiNX-$tag-source.zip"; Type = 'application/zip' }
)
foreach ($a in $uploads) {
    $len = (Get-Item -LiteralPath $a.Path).Length
    Write-Output ("Uploading {0} ({1} bytes) ..." -f $a.Name, $len)
    $uri = "https://uploads.github.com/repos/$Repository/releases/$($release.id)/assets?name=$($a.Name)"
    $up = Invoke-RestMethod -Method Post -Uri $uri -Headers $headers -ContentType $a.Type -InFile $a.Path -TimeoutSec 500
    Write-Output ("OK {0} size={1} digest={2}" -f $up.name, $up.size, $up.digest)
}
