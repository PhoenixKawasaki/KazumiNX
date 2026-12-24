# Upload/replace the NRO on an existing GitHub Release. GitHub generates the
# source ZIP/TAR archives automatically from the release tag; do not package
# or upload a local source archive. No version bump or tokens in this script.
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
# Local README.md is the canonical English README for every upload. Never
# replace it with a localized README from another branch or remote edit.
$readmeText = Get-Content (Join-Path $root 'README.md') -Raw -Encoding UTF8
if ($readmeText -match '[\u4e00-\u9fff]') {
    throw 'README.md must contain no Chinese text; keep the upload README in English.'
}
$nro = Join-Path $root 'build-switch\KazumiNX.nro'
if (-not (Test-Path $nro)) { throw 'Missing build-switch/KazumiNX.nro; run scripts/build_switch.sh first.' }
Write-Output ("Keeping existing release id={0} tag={1}; replacing assets only." -f $release.id, $tag)
foreach ($old in @($release.assets)) {
    if ($old.name -in @("KazumiNX-$tag.nro", "KazumiNX-$tag-source.zip", 'KazumiNX.nro', 'KazumiNX-source.zip')) {
        Write-Output "Removing old manually attached asset $($old.name) (GitHub provides generated source archives automatically)"
        Invoke-RestMethod -Method Delete -Uri "$api/releases/assets/$($old.id)" -Headers $headers -TimeoutSec 60
    }
}
$uploads = @(
    @{ Path = $nro; Name = "KazumiNX-$tag.nro"; Type = 'application/octet-stream' }
)
foreach ($a in $uploads) {
    $len = (Get-Item -LiteralPath $a.Path).Length
    Write-Output ("Uploading {0} ({1} bytes) ..." -f $a.Name, $len)
    $uri = "https://uploads.github.com/repos/$Repository/releases/$($release.id)/assets?name=$($a.Name)"
    $up = Invoke-RestMethod -Method Post -Uri $uri -Headers $headers -ContentType $a.Type -InFile $a.Path -TimeoutSec 500
    Write-Output ("OK {0} size={1} digest={2}" -f $up.name, $up.size, $up.digest)
}
