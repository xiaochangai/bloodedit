#Requires -Version 7.0
param([switch]$Release)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath (Join-Path $PSScriptRoot '..')
try {
    . "$PSScriptRoot/windows-common.ps1"
    $mode = if ($Release) { '--release' } else { '--dev' }
    Invoke-BloodEditChecks @('test', '--engine', 'native', $mode)
    $null = [IO.Directory]::CreateDirectory((Join-Path $PWD 'build'))
    $smoke = Join-Path $PWD 'build\win32-smoke.exe'
    Invoke-BloodEditTool $clang @('-std=c11', '-Wall', '-Wextra', '-Werror', '-fuse-ld=lld',
        'native\win32_smoke.c', '-o', $smoke, '-luser32', '-lgdi32', '-lcomctl32',
        '-lcomdlg32', '-lshell32', '-lole32', '-luuid', '-ladvapi32')
    Invoke-BloodEditTool $smoke @()
    Write-Host 'BloodEdit tests passed'
} finally {
    Pop-Location
}
