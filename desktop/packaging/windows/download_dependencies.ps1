[CmdletBinding()]
param(
    [string]$DestinationRoot = (Join-Path $PSScriptRoot "../../build/windows-dependencies"),
    [string]$LockFile = (Join-Path $PSScriptRoot "dependencies.lock.json")
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.IO.Compression

$LockFile = (Resolve-Path $LockFile).Path
$Lock = Get-Content -Raw -LiteralPath $LockFile | ConvertFrom-Json
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "../../..")).Path
$DestinationRoot = [System.IO.Path]::GetFullPath($DestinationRoot)
$CacheDir = Join-Path $DestinationRoot "cache"
$BinDir = Join-Path $DestinationRoot "bin"
$ModelsDir = Join-Path $DestinationRoot "models"
$LicenseDir = Join-Path $DestinationRoot "licenses"
foreach ($directory in @($DestinationRoot, $CacheDir, $BinDir, $ModelsDir, $LicenseDir)) {
    New-Item -ItemType Directory -Force -Path $directory | Out-Null
}

function Assert-FileHash([string]$Path, [string]$Expected) {
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant()
    if ($actual -ne $Expected.ToLowerInvariant()) {
        throw "SHA-256 mismatch for ${Path}: expected $Expected, got $actual"
    }
}

function Get-VerifiedDownload([string]$Url, [string]$Path, [string]$ExpectedHash) {
    if (Test-Path $Path -PathType Leaf) {
        $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant()
        if ($actual -eq $ExpectedHash.ToLowerInvariant()) {
            return
        }
        Remove-Item -Force -LiteralPath $Path
    }

    $temporary = "$Path.download"
    Remove-Item -Force -ErrorAction SilentlyContinue -LiteralPath $temporary
    Write-Host "Downloading $Url"
    Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $temporary
    Assert-FileHash $temporary $ExpectedHash
    Move-Item -Force -LiteralPath $temporary -Destination $Path
}

function Expand-GzipFile([string]$Source, [string]$Destination) {
    $input = [System.IO.File]::OpenRead($Source)
    try {
        $gzip = [System.IO.Compression.GzipStream]::new($input, [System.IO.Compression.CompressionMode]::Decompress)
        try {
            $output = [System.IO.File]::Create($Destination)
            try {
                $gzip.CopyTo($output)
            }
            finally {
                $output.Dispose()
            }
        }
        finally {
            $gzip.Dispose()
        }
    }
    finally {
        $input.Dispose()
    }
}

$ffmpeg = $Lock.ffmpeg
$ffmpegExe = Join-Path $BinDir "ffmpeg.exe"
$ffprobeExe = Join-Path $BinDir "ffprobe.exe"
$ffmpegLicense = Join-Path $LicenseDir "FFmpeg.LICENSE"
$ffmpegReadme = Join-Path $LicenseDir "FFmpeg.README.txt"
$ffmpegReady = (Test-Path $ffmpegExe) -and (Test-Path $ffprobeExe) -and (Test-Path $ffmpegLicense) -and (Test-Path $ffmpegReadme)
if ($ffmpegReady) {
    Assert-FileHash $ffmpegExe $ffmpeg.ffmpegSha256
    Assert-FileHash $ffprobeExe $ffmpeg.ffprobeSha256
    Assert-FileHash $ffmpegLicense $ffmpeg.licenseSha256
    Assert-FileHash $ffmpegReadme $ffmpeg.readmeSha256
}
else {
    $sevenZip = Get-Command 7z -ErrorAction SilentlyContinue
    if (-not $sevenZip) {
        throw "7z is required to extract the pinned FFmpeg archive"
    }
    $archive = Join-Path $CacheDir ([System.IO.Path]::GetFileName($ffmpeg.archiveUrl))
    Get-VerifiedDownload $ffmpeg.archiveUrl $archive $ffmpeg.archiveSha256

    $extractDir = Join-Path $CacheDir "ffmpeg-extract"
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue -LiteralPath $extractDir
    New-Item -ItemType Directory -Force -Path $extractDir | Out-Null
    & $sevenZip.Source x $archive "-o$extractDir" -y
    if ($LASTEXITCODE -ne 0) {
        throw "7z failed to extract FFmpeg with exit code $LASTEXITCODE"
    }

    $packageRoot = Join-Path $extractDir $ffmpeg.archiveRoot
    Copy-Item -Force -LiteralPath (Join-Path $packageRoot "bin/ffmpeg.exe") -Destination $ffmpegExe
    Copy-Item -Force -LiteralPath (Join-Path $packageRoot "bin/ffprobe.exe") -Destination $ffprobeExe
    Copy-Item -Force -LiteralPath (Join-Path $packageRoot "LICENSE") -Destination $ffmpegLicense
    Copy-Item -Force -LiteralPath (Join-Path $packageRoot "README.txt") -Destination $ffmpegReadme
    Remove-Item -Recurse -Force -LiteralPath $extractDir

    Assert-FileHash $ffmpegExe $ffmpeg.ffmpegSha256
    Assert-FileHash $ffprobeExe $ffmpeg.ffprobeSha256
    Assert-FileHash $ffmpegLicense $ffmpeg.licenseSha256
    Assert-FileHash $ffmpegReadme $ffmpeg.readmeSha256
}

$modelBase = "https://huggingface.co/$($Lock.models.repository)/resolve/$($Lock.models.revision)/models"
foreach ($model in $Lock.models.files) {
    $destination = Join-Path $ModelsDir $model.name
    if (Test-Path $destination -PathType Leaf) {
        $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $destination).Hash.ToLowerInvariant()
        if ($actual -eq $model.sha256.ToLowerInvariant()) {
            continue
        }
        Remove-Item -Force -LiteralPath $destination
    }

    $sourceName = if ($model.PSObject.Properties.Name -contains "sourceName") { $model.sourceName } else { $model.name }
    $archiveName = "$sourceName.gz"
    $archive = Join-Path $CacheDir $archiveName
    Get-VerifiedDownload "$modelBase/$archiveName" $archive $model.archiveSha256

    if ($model.PSObject.Properties.Name -contains "sourceName") {
        $source = Join-Path $CacheDir $sourceName
        if (-not (Test-Path $source -PathType Leaf)) {
            Expand-GzipFile $archive $source
        }
        Assert-FileHash $source $model.sourceSha256
        $python = Get-Command python -ErrorAction SilentlyContinue
        if (-not $python) {
            throw "Python is required to generate the deterministic en-ru model subset"
        }
        & $python.Source (Join-Path $ProjectRoot $model.generator) $source $destination --languages $model.languages
        if ($LASTEXITCODE -ne 0) {
            throw "Model subset generation failed with exit code $LASTEXITCODE"
        }
    }
    else {
        Expand-GzipFile $archive $destination
    }
    Assert-FileHash $destination $model.sha256
}

Write-Host "Verified Windows dependencies: $DestinationRoot"
