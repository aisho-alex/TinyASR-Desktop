[CmdletBinding()]
param(
    [string]$Version,
    [string]$OutputDir = (Join-Path $PSScriptRoot "../dist"),
    [switch]$AllowModified
)

$ErrorActionPreference = "Stop"
$Desktop = $PSScriptRoot
$Root = (Resolve-Path (Join-Path $Desktop "..")).Path
if (-not $AllowModified) {
    $state = & git -C $Root status --porcelain --untracked-files=no
    if (-not [string]::IsNullOrWhiteSpace($state)) {
        throw "Refusing to archive a modified source tree. Commit changes or use -AllowModified for diagnostics."
    }
}

if ([string]::IsNullOrWhiteSpace($Version)) {
    $cmakeText = Get-Content -Raw -LiteralPath (Join-Path $Desktop "CMakeLists.txt")
    $match = [regex]::Match($cmakeText, 'project\(TinyASRDesktop\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)')
    if (-not $match.Success) {
        throw "Unable to read application version from CMakeLists.txt"
    }
    $Version = $match.Groups[1].Value
}

$OutputDir = [System.IO.Path]::GetFullPath($OutputDir)
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$work = Join-Path $Desktop "build/SourcePackage"
$stage = Join-Path $work "TinyASRDesktop-$Version-source"
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue -LiteralPath $work
New-Item -ItemType Directory -Force -Path $stage | Out-Null

$rootArchive = Join-Path $work "root.zip"
& git -C $Root archive --format=zip --output=$rootArchive HEAD
if ($LASTEXITCODE -ne 0) { throw "git archive failed for the main repository" }
Expand-Archive -LiteralPath $rootArchive -DestinationPath $stage -Force

$submoduleStage = Join-Path $stage "tinyasr"
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue -LiteralPath $submoduleStage
New-Item -ItemType Directory -Force -Path $submoduleStage | Out-Null
$submoduleArchive = Join-Path $work "tinyasr.zip"
& git -C (Join-Path $Root "tinyasr") archive --format=zip --output=$submoduleArchive HEAD
if ($LASTEXITCODE -ne 0) { throw "git archive failed for the TinyASR submodule" }
Expand-Archive -LiteralPath $submoduleArchive -DestinationPath $submoduleStage -Force
# Upstream tracks every compressed language pack (~1.3 GB). They are binary
# dependencies, not corresponding source; the required pack is pinned separately.
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue -LiteralPath (Join-Path $submoduleStage "models")

$output = Join-Path $OutputDir "TinyASRDesktop-$Version-source.zip"
Remove-Item -Force -ErrorAction SilentlyContinue -LiteralPath $output
Compress-Archive -CompressionLevel Optimal -LiteralPath $stage -DestinationPath $output
$sourceSize = (Get-Item -LiteralPath $output).Length
if ($sourceSize -gt 64MB) {
    throw "Source archive is unexpectedly large ($sourceSize bytes); inspect bundled binary artifacts"
}
Write-Host "Created source archive: $output ($sourceSize bytes)"
