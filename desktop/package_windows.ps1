[CmdletBinding()]
param(
    [ValidateSet("Release")]
    [string]$BuildType = "Release",
    [string]$Version,
    [string]$DependenciesRoot = (Join-Path $PSScriptRoot "build/windows-dependencies"),
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$Desktop = $PSScriptRoot
$Root = (Resolve-Path (Join-Path $Desktop "..")).Path
$BuildDir = Join-Path $Desktop "build/Windows"
$DependenciesScript = Join-Path $Desktop "packaging/windows/download_dependencies.ps1"
$DependenciesRoot = [System.IO.Path]::GetFullPath($DependenciesRoot)

& $DependenciesScript -DestinationRoot $DependenciesRoot
$env:TINYASR_FFMPEG = Join-Path $DependenciesRoot "bin/ffmpeg.exe"
$env:TINYASR_FFPROBE = Join-Path $DependenciesRoot "bin/ffprobe.exe"

if (-not $SkipBuild) {
    & (Join-Path $Desktop "build_windows.ps1") -BuildType $BuildType
}

if ([string]::IsNullOrWhiteSpace($Version)) {
    $cmakeText = Get-Content -Raw -LiteralPath (Join-Path $Desktop "CMakeLists.txt")
    $versionMatch = [regex]::Match($cmakeText, 'project\(TinyASRDesktop\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)')
    if (-not $versionMatch.Success) {
        throw "Unable to read application version from CMakeLists.txt"
    }
    $Version = $versionMatch.Groups[1].Value
}

$appCandidates = @(
    (Join-Path $BuildDir "TinyASRDesktop_artefacts/$BuildType/TinyASR Desktop.exe"),
    (Join-Path $BuildDir "TinyASRDesktop_artefacts/$BuildType/TinyASRDesktop.exe")
)
$App = $appCandidates | Where-Object { Test-Path $_ -PathType Leaf } | Select-Object -First 1
if (-not $App) {
    throw "Windows application executable was not found: $($appCandidates -join ', ')"
}

$packageName = "TinyASRDesktop-$Version-windows-x64"
$packageRoot = Join-Path $Desktop "build/WindowsPackage"
$stage = Join-Path $packageRoot $packageName
$modelsStage = Join-Path $stage "models"
$licensesStage = Join-Path $stage "licenses"
$dist = Join-Path $Root "dist"
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue -LiteralPath $stage
foreach ($directory in @($modelsStage, $licensesStage, $dist)) {
    New-Item -ItemType Directory -Force -Path $directory | Out-Null
}

Copy-Item -Force -LiteralPath $App -Destination (Join-Path $stage "TinyASRDesktop.exe")
Copy-Item -Force -LiteralPath $env:TINYASR_FFMPEG -Destination (Join-Path $stage "ffmpeg.exe")
Copy-Item -Force -LiteralPath $env:TINYASR_FFPROBE -Destination (Join-Path $stage "ffprobe.exe")

$lock = Get-Content -Raw -LiteralPath (Join-Path $Desktop "packaging/windows/dependencies.lock.json") | ConvertFrom-Json
foreach ($model in $lock.models.files) {
    Copy-Item -Force -LiteralPath (Join-Path $DependenciesRoot "models/$($model.name)") -Destination (Join-Path $modelsStage $model.name)
}

Copy-Item -Force -LiteralPath (Join-Path $Root "LICENSE") -Destination (Join-Path $licensesStage "TinyASRDesktop.AGPL-3.0.txt")
Copy-Item -Force -LiteralPath (Join-Path $Root "NOTICE.md") -Destination (Join-Path $licensesStage "NOTICE.md")
Copy-Item -Force -LiteralPath (Join-Path $Root "tinyasr/LICENSE") -Destination (Join-Path $licensesStage "TinyASR.GPL-3.0.txt")
Copy-Item -Force -LiteralPath (Join-Path $Root "tinyasr/LICENSE-EXCEPTION.md") -Destination (Join-Path $licensesStage "TinyASR.LICENSE-EXCEPTION.md")
Copy-Item -Force -LiteralPath (Join-Path $BuildDir "_deps/juce-src/LICENSE.md") -Destination (Join-Path $licensesStage "JUCE.LICENSE.md")
Copy-Item -Force -LiteralPath (Join-Path $DependenciesRoot "licenses/FFmpeg.LICENSE") -Destination (Join-Path $licensesStage "FFmpeg.LICENSE")
Copy-Item -Force -LiteralPath (Join-Path $DependenciesRoot "licenses/FFmpeg.README.txt") -Destination (Join-Path $licensesStage "FFmpeg.README.txt")
Copy-Item -Force -LiteralPath (Join-Path $Desktop "packaging/windows/licenses/SileroVAD.LICENSE") -Destination (Join-Path $licensesStage "SileroVAD.LICENSE")
Copy-Item -Force -LiteralPath (Join-Path $Desktop "packaging/windows/licenses/SQLite.NOTICE.txt") -Destination (Join-Path $licensesStage "SQLite.NOTICE.txt")
Copy-Item -Force -LiteralPath (Join-Path $Desktop "packaging/windows/SOURCES.md") -Destination (Join-Path $licensesStage "SOURCES.md")
Copy-Item -Force -LiteralPath (Join-Path $Desktop "packaging/windows/dependencies.lock.json") -Destination (Join-Path $licensesStage "dependencies.lock.json")

$forbidden = Get-ChildItem -Recurse -File -LiteralPath $stage | Where-Object {
    $_.Extension -in @(".gz", ".pdb", ".py", ".pyc") -or $_.FullName -match '[\\/]\.venv[\\/]'
}
if ($forbidden) {
    throw "Forbidden files in Windows staging: $($forbidden.FullName -join ', ')"
}

$buildInfo = Join-Path $dist "build-info-windows-x64.txt"
$sourceRevision = (& git -C $Root rev-parse HEAD).Trim()
$sourceState = if ([string]::IsNullOrWhiteSpace((& git -C $Root status --porcelain --untracked-files=no))) { "clean" } else { "modified" }
$submoduleRevision = (& git -C $Root submodule status tinyasr).Trim()
$runUrl = if ($env:GITHUB_SERVER_URL -and $env:GITHUB_REPOSITORY -and $env:GITHUB_RUN_ID) {
    "$env:GITHUB_SERVER_URL/$env:GITHUB_REPOSITORY/actions/runs/$env:GITHUB_RUN_ID"
} else { "local" }

$lines = @(
    "Package: $packageName.zip",
    "Desktop source revision: $sourceRevision",
    "Desktop source state: $sourceState",
    "GitHub Actions run: $runUrl",
    "Build platform: $([System.Runtime.InteropServices.RuntimeInformation]::OSDescription)",
    "PowerShell: $($PSVersionTable.PSVersion)",
    "Compiler: $(if (Get-Command cl -ErrorAction SilentlyContinue) { (& cl 2>&1 | Select-Object -First 1) -join '' } else { 'MSVC 2022 (Visual Studio generator)' })",
    "Rust: $(& rustc --version)",
    "CMake: $((& cmake --version | Select-Object -First 1) -join '')",
    "JUCE: $($lock.juce.version) ($($lock.juce.sha256))",
    "SQLite: $($lock.sqlite.version) ($($lock.sqlite.sha256))",
    "FFmpeg: $($lock.ffmpeg.version)",
    "FFmpeg source: $($lock.ffmpeg.sourceUrl)",
    "TinyASR submodule: $submoduleRevision",
    "Target: $($lock.windowsTarget)",
    "CRT: static MSVC runtime / Rust +crt-static",
    "Authenticode: unsigned",
    "Models revision: $($lock.models.revision)"
)
foreach ($model in $lock.models.files) {
    $modelPath = Join-Path $modelsStage $model.name
    $lines += "Model SHA-256 $($model.name): $((Get-FileHash -Algorithm SHA256 -LiteralPath $modelPath).Hash.ToLowerInvariant())"
}
$lines += "Packaged files:"
Get-ChildItem -Recurse -File -LiteralPath $stage | Sort-Object FullName | ForEach-Object {
    $relative = $_.FullName.Substring($stage.Length + 1).Replace('\', '/')
    $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash.ToLowerInvariant()
    $lines += "  $hash  $($_.Length)  $relative"
}
$dumpbin = Get-Command dumpbin -ErrorAction SilentlyContinue
if ($dumpbin) {
    $lines += "Application PE dependencies:"
    $lines += (& $dumpbin.Source /nologo /dependents (Join-Path $stage "TinyASRDesktop.exe") 2>&1 | Out-String).TrimEnd()
}
$lines | Set-Content -Encoding utf8 -LiteralPath $buildInfo

$zip = Join-Path $dist "$packageName.zip"
Remove-Item -Force -ErrorAction SilentlyContinue -LiteralPath $zip
Compress-Archive -CompressionLevel Optimal -LiteralPath $stage -DestinationPath $zip
$zipSize = (Get-Item -LiteralPath $zip).Length
if ($zipSize -gt 512MB) {
    throw "Windows ZIP is unexpectedly large ($zipSize bytes); inspect packaged binary artifacts"
}
$zipHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
"$zipHash  $packageName.zip" | Set-Content -Encoding ascii -LiteralPath (Join-Path $dist "SHA256SUMS-windows-x64.txt")

Write-Host "Created: $zip"
Write-Host "Build info: $buildInfo"
Write-Host "Authenticode: unsigned"
