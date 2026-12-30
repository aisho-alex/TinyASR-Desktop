[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$BuildDir,
    [Parameter(Mandatory = $true)][string]$Configuration,
    [Parameter(Mandatory = $true)][string]$Russian,
    [Parameter(Mandatory = $true)][string]$English,
    [Parameter(Mandatory = $true)][string]$WorkDir,
    [Parameter(Mandatory = $true)][string]$RussianText,
    [Parameter(Mandatory = $true)][string]$EnglishText,
    [string]$ModelsDir = $env:TINYASR_MODELS_DIR
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
$Models = if ([string]::IsNullOrWhiteSpace($ModelsDir)) {
    Join-Path $Root "models"
} else {
    (Resolve-Path $ModelsDir).Path
}
$BuildDir = (Resolve-Path $BuildDir).Path
$Russian = (Resolve-Path $Russian).Path
$English = (Resolve-Path $English).Path

function Find-TestExecutable([string]$Name) {
    $candidates = @(
        (Join-Path $BuildDir "$Configuration/$Name.exe"),
        (Join-Path $BuildDir "$Name.exe")
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate -PathType Leaf) {
            return $candidate
        }
    }
    throw "Test executable not found: $Name ($($candidates -join ', '))"
}

function Invoke-Checked([string]$File, [string[]]$Arguments) {
    & $File @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed with exit code ${LASTEXITCODE}: $File"
    }
}

$Asr = Find-TestExecutable "TinyASRAsrSmoke"
$Streaming = Find-TestExecutable "TinyASRStreamingSmoke"
$Media = Find-TestExecutable "TinyASRMediaSmoke"
$Lifecycle = Find-TestExecutable "TinyASRWorkerLifecycleSmoke"

$Ffmpeg = $env:TINYASR_FFMPEG
$Ffprobe = $env:TINYASR_FFPROBE
if ([string]::IsNullOrWhiteSpace($Ffmpeg)) {
    $Ffmpeg = (Get-Command ffmpeg -ErrorAction Stop).Source
}
if ([string]::IsNullOrWhiteSpace($Ffprobe)) {
    $Ffprobe = (Get-Command ffprobe -ErrorAction Stop).Source
}
$env:TINYASR_FFMPEG = $Ffmpeg
$env:TINYASR_FFPROBE = $Ffprobe

if (-not (Test-Path (Join-Path $Models "en-ru-uk.tzf") -PathType Leaf)) {
    throw "Speech model is missing from $Models"
}
if (Test-Path $WorkDir) {
    Remove-Item -Recurse -Force $WorkDir
}
New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null

$Mp3 = Join-Path $WorkDir "russian.mp3"
$Mp4 = Join-Path $WorkDir "russian.mp4"
$NoAudio = Join-Path $WorkDir "no-audio.mp4"
$Long = Join-Path $WorkDir "long.mp3"

Invoke-Checked $Ffmpeg @("-nostdin", "-v", "error", "-y", "-i", $Russian, "-codec:a", "libmp3lame", "-b:a", "96k", $Mp3)
Invoke-Checked $Ffmpeg @("-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", "color=c=black:s=64x64:r=10", "-i", $Russian, "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", $Mp4)
Invoke-Checked $Ffmpeg @("-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", "color=c=black:s=64x64:r=10", "-t", "0.2", "-an", "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", $NoAudio)
Invoke-Checked $Ffmpeg @("-nostdin", "-v", "error", "-y", "-stream_loop", "7", "-i", $Russian, "-codec:a", "libmp3lame", "-b:a", "64k", $Long)

Write-Host "[integration] FFmpeg decoding and error paths"
Invoke-Checked $Media @((Join-Path $WorkDir "media"), $NoAudio)

function File-Test([string]$InputFile, [string]$Language, [string]$ExpectedLanguage, [string]$ExpectedText, [string]$OutputName) {
    Write-Host "[integration] file: $(Split-Path -Leaf $InputFile), language=$Language"
    $output = Join-Path $WorkDir "$OutputName.json"
    & $Asr $InputFile --models-dir $Models --language $Language --threads 2 `
        --expect-language $ExpectedLanguage --expect-text $ExpectedText > $output
    if ($LASTEXITCODE -ne 0) {
        throw "ASR integration failed for $InputFile"
    }
}

File-Test $Russian "auto" "ru" $RussianText "russian-auto"
File-Test $Russian "ru" "ru" $RussianText "russian-manual"
File-Test $English "auto" "en" $EnglishText "english-auto"
File-Test $Mp3 "ru" "ru" $RussianText "russian-mp3"
File-Test $Mp4 "auto" "ru" $RussianText "russian-mp4"

Write-Host "[integration] streaming Russian auto"
& $Streaming $Russian --models-dir $Models --language auto --threads 2 --events `
    --expect-language ru --expect-text $RussianText > (Join-Path $WorkDir "streaming-ru.json")
if ($LASTEXITCODE -ne 0) { throw "Russian streaming integration failed" }

Write-Host "[integration] streaming English auto"
& $Streaming $English --models-dir $Models --language auto --threads 2 --events `
    --expect-language en --expect-text $EnglishText > (Join-Path $WorkDir "streaming-en.json")
if ($LASTEXITCODE -ne 0) { throw "English streaming integration failed" }

Write-Host "[integration] long-file cancellation"
& $Asr $Long --models-dir $Models --language ru --threads 2 --cancel-after 0.2 `
    > (Join-Path $WorkDir "cancelled.out") 2> (Join-Path $WorkDir "cancelled.err")
$cancelStatus = $LASTEXITCODE
if ($cancelStatus -ne 130) {
    throw "Expected cancellation exit code 130, got $cancelStatus"
}

Write-Host "[integration] worker cancellation/restart/fast destruction"
Invoke-Checked $Lifecycle @($Russian, $Long, $Models)

Write-Host "PASS: model auto/manual, RU/EN, WAV/MP3/MP4, streaming, FFmpeg errors and worker lifecycle"
