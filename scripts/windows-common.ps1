# Dot-sourced from the build/test scripts in the repository root.
$ErrorActionPreference = 'Stop'
if (-not $IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Run PowerShell 7 x64 on Windows.'
}
if ($env:VSCMD_ARG_TGT_ARCH -notin 'x64', 'amd64') {
    throw 'Start pwsh from an x64 Native Tools prompt for Visual Studio.'
}
$local = Join-Path $PSScriptRoot '..\.tools\windows\bin\blood.exe'
$blood = if (Test-Path -LiteralPath $local) { (Resolve-Path -LiteralPath $local).Path }
         else { (Get-Command blood.exe -CommandType Application | Select-Object -First 1).Source }
$version = & $blood --version
if ($LASTEXITCODE -ne 0 -or "$version" -notmatch '^blood 0\.0\.23(\s|$)') {
    throw "Expected Blood 0.0.23, got $version"
}
Write-Host "$blood - $version"
$clang = (Get-Command clang.exe -CommandType Application | Select-Object -First 1).Source
$null = Get-Command lld-link.exe -CommandType Application
$compiler = (& $clang --version) -join ' '
if ($LASTEXITCODE -ne 0 -or $compiler -notmatch 'clang version (\d+)' -or [int]$Matches[1] -lt 16 -or
    $compiler -notmatch 'Target: x86_64-.*windows-msvc') {
    throw "Expected clang 16+ targeting x86_64 Windows MSVC, got $compiler"
}

function Invoke-BloodEditTool([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program $Arguments failed ($LASTEXITCODE)" }
}

function Invoke-BloodEditChecks([string[]]$Command) {
    $oldCC = $env:BLOOD_CC
    $oldStore = $env:BLOOD_STD_STORE
    $oldCache = $env:BLOOD_NO_VERDICT_CACHE
    try {
        $env:BLOOD_CC = $clang
        $env:BLOOD_STD_STORE = $null
        $env:BLOOD_NO_VERDICT_CACHE = '1'
        Invoke-BloodEditTool $blood @('check')
        Invoke-BloodEditTool $blood @('lint')
        Invoke-BloodEditTool $blood $Command
    } finally {
        $env:BLOOD_CC = $oldCC
        $env:BLOOD_STD_STORE = $oldStore
        $env:BLOOD_NO_VERDICT_CACHE = $oldCache
    }
}
