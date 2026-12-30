[CmdletBinding()]
param(
    [ValidateSet("Release")]
    [string]$BuildType = "Release",
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$CtestArguments
)

$ErrorActionPreference = "Stop"
$BuildDir = Join-Path $PSScriptRoot "build/Windows"

if (-not (Get-Command ctest -ErrorAction SilentlyContinue)) {
    throw "ctest is not available in PATH"
}
if (-not (Test-Path (Join-Path $BuildDir "CTestTestfile.cmake"))) {
    throw "Windows build tree is not configured. Run desktop/build_windows.ps1 first."
}

& ctest --test-dir $BuildDir -C $BuildType --output-on-failure --parallel 1 @CtestArguments
if ($LASTEXITCODE -ne 0) {
    throw "CTest failed with exit code $LASTEXITCODE"
}
