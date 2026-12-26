#Requires -Version 7.0
param([string]$OutPath = 'dist\bloodedit.exe', [switch]$Dev)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath (Join-Path $PSScriptRoot '..')
try {
    . "$PSScriptRoot/windows-common.ps1"
    $mt = (Get-Command mt.exe -CommandType Application | Select-Object -First 1).Source
    $out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutPath)
    if ([IO.Path]::GetExtension($out) -ne '.exe') { throw 'OutPath must end in .exe' }
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($out))
    $mode = if ($Dev) { '--dev' } else { '--release' }
    Invoke-BloodEditChecks @('build', 'bloodedit.main', $mode, '--target', 'x86_64-pc-windows-msvc', '-o', $out)
    # Replace the generated manifest in resource 1, retaining DPI, UAC and UTF-8 settings.
    Invoke-BloodEditTool $mt @('-nologo', '-manifest', 'native\bloodedit.manifest', "-outputresource:$out;#1")
    $pe = [IO.BinaryReader]::new([IO.File]::OpenRead($out))
    try {
        $pe.BaseStream.Position = 0x3c
        $offset = $pe.ReadUInt32()
        $pe.BaseStream.Position = $offset
        if ($pe.ReadUInt32() -ne 0x4550 -or $pe.ReadUInt16() -ne 0x8664) { throw 'Expected AMD64 PE' }
        $pe.BaseStream.Position = $offset + 24
        if ($pe.ReadUInt16() -ne 0x20b) { throw 'Expected PE32+' }
        $pe.BaseStream.Position = $offset + 24 + 68
        if ($pe.ReadUInt16() -ne 2) { throw 'Expected Windows GUI subsystem' }
    } finally {
        $pe.Dispose()
    }
    # A GUI executable must be waited on explicitly and given redirected handles.
    $start = [Diagnostics.ProcessStartInfo]::new($out)
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.ArgumentList.Add('--version')
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit(15000)) { $process.Kill(); throw 'Version probe timed out' }
        $banner = $process.StandardOutput.ReadToEnd().Trim()
        if ($process.ExitCode -ne 0 -or $banner -ne 'BloodEdit 0.2.2 (Blood 0.0.23)') {
            throw "Version probe failed. $banner $($process.StandardError.ReadToEnd())"
        }
    } finally {
        $process.Dispose()
    }
    Write-Host "Verified Windows x64 GUI executable at $out"
} finally {
    Pop-Location
}
