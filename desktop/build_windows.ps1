[CmdletBinding()]
param(
    [ValidateSet("Release")]
    [string]$BuildType = "Release",
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$CMakeArguments
)

$ErrorActionPreference = "Stop"
$Desktop = $PSScriptRoot
$BuildDir = Join-Path $Desktop "build/Windows"

foreach ($tool in @("cmake", "cargo", "rustc")) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        throw "Required build tool is not available in PATH: $tool"
    }
}

& cmake -S $Desktop -B $BuildDir -G "Visual Studio 17 2022" -A x64 `
    -DBUILD_TESTING=ON -DCMAKE_CONFIGURATION_TYPES=Release @CMakeArguments
if ($LASTEXITCODE -ne 0) {
    throw "CMake configure failed with exit code $LASTEXITCODE"
}

& cmake --build $BuildDir --config $BuildType --parallel
if ($LASTEXITCODE -ne 0) {
    throw "CMake build failed with exit code $LASTEXITCODE"
}
