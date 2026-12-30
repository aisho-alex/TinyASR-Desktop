[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$PackageZip,
    [ValidateSet("Release")][string]$BuildType = "Release",
    [string]$RussianFixture = (Join-Path $PSScriptRoot "tests/fixtures/russian.wav"),
    [string]$SmokeRoot = (Join-Path $PSScriptRoot "build/WindowsPackage/smoke-кириллица с пробелами")
)

$ErrorActionPreference = "Stop"
$Desktop = $PSScriptRoot
$BuildDir = Join-Path $Desktop "build/Windows"
$PackageZip = (Resolve-Path $PackageZip).Path
$RussianFixture = (Resolve-Path $RussianFixture).Path

Remove-Item -Recurse -Force -ErrorAction SilentlyContinue -LiteralPath $SmokeRoot
New-Item -ItemType Directory -Force -Path $SmokeRoot | Out-Null
Expand-Archive -LiteralPath $PackageZip -DestinationPath $SmokeRoot -Force

$App = Get-ChildItem -Recurse -Filter "TinyASRDesktop.exe" -LiteralPath $SmokeRoot | Select-Object -First 1
if (-not $App) {
    throw "TinyASRDesktop.exe is missing from the package"
}
$Stage = $App.Directory.FullName
foreach ($name in @("ffmpeg.exe", "ffprobe.exe")) {
    if (-not (Test-Path (Join-Path $Stage $name) -PathType Leaf)) {
        throw "Bundled media tool is missing: $name"
    }
}
$lock = Get-Content -Raw -LiteralPath (Join-Path $Stage "licenses/dependencies.lock.json") | ConvertFrom-Json
foreach ($model in $lock.models.files) {
    $path = Join-Path $Stage "models/$($model.name)"
    if (-not (Test-Path $path -PathType Leaf)) {
        throw "Bundled model is missing: $($model.name)"
    }
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLowerInvariant()
    if ($actual -ne $model.sha256.ToLowerInvariant()) {
        throw "Packaged model hash mismatch: $($model.name)"
    }
}

$asrCandidates = @(
    (Join-Path $BuildDir "$BuildType/TinyASRAsrSmoke.exe"),
    (Join-Path $BuildDir "TinyASRAsrSmoke.exe")
)
$Asr = $asrCandidates | Where-Object { Test-Path $_ -PathType Leaf } | Select-Object -First 1
if (-not $Asr) {
    throw "TinyASRAsrSmoke.exe was not found in the developer build"
}

& $Asr $RussianFixture --models-dir (Join-Path $Stage "models") `
    --ffmpeg (Join-Path $Stage "ffmpeg.exe") --ffprobe (Join-Path $Stage "ffprobe.exe") `
    --language auto --threads 2 --expect-language ru --expect-text "достопримечательности" `
    > (Join-Path $SmokeRoot "package-smoke.json")
if ($LASTEXITCODE -ne 0) {
    throw "Packaged ASR smoke test failed with exit code $LASTEXITCODE"
}

$forbidden = Get-ChildItem -Recurse -File -LiteralPath $Stage | Where-Object {
    $_.Extension -in @(".gz", ".pdb", ".py", ".pyc") -or $_.FullName -match '[\\/]\.venv[\\/]'
}
if ($forbidden) {
    throw "Forbidden files found in the package: $($forbidden.FullName -join ', ')"
}

$signature = Get-AuthenticodeSignature -LiteralPath $App.FullName
Write-Host "Package smoke passed: $Stage"
Write-Host "Application signature status: $($signature.Status)"
