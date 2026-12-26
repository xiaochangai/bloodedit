#Requires -Version 7.0
# Stamp and verify notices in the standalone, unsigned Windows release executable.
param([Parameter(Mandatory)][string]$ExePath,
      [Parameter(Mandatory)][string]$OutDir,
      [Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw 'Requires Windows' }
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw 'Invalid release version' }
Push-Location -LiteralPath (Join-Path $PSScriptRoot '..')
try {
    $source = (Resolve-Path -LiteralPath $ExePath).Path
    $out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
    $null = [IO.Directory]::CreateDirectory($out)
    $exe = Join-Path $out 'BloodEdit-windows-x64.exe'
    Copy-Item -LiteralPath $source -Destination $exe
    $toolRoot = (Resolve-Path -LiteralPath '.tools\windows').Path
    function Find-ToolNotice([string]$Name) {
        foreach ($dir in @($toolRoot, (Join-Path $toolRoot 'share\blood'))) {
            $p = Join-Path $dir $Name
            if (Test-Path -LiteralPath $p -PathType Leaf) { return $p }
        }
        throw "Pinned Blood toolchain notice missing: $Name"
    }
    # Preserve complete project and upstream notices in raw PE resources (RT_RCDATA).
    $notices = [ordered]@{
        BLOODEDIT_LICENSE = (Resolve-Path -LiteralPath LICENSE).Path
        BLOODEDIT_LEGACY_MIT = (Resolve-Path -LiteralPath LICENSE-MIT-legacy).Path
        BLOOD_TOOLCHAIN_LICENSE = (Find-ToolNotice 'LICENSE')
        BLOOD_THIRD_PARTY_NOTICES = (Find-ToolNotice 'THIRD-PARTY-NOTICES.md')
        BLOOD_UNICODE_LICENSE = (Find-ToolNotice 'UNICODE-LICENSE.txt')
    }
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
public static class BloodEditReleaseResources {
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="BeginUpdateResourceW")]
    public static extern IntPtr Begin(string file, [MarshalAs(UnmanagedType.Bool)] bool deleteExisting);
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="UpdateResourceW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool Update(IntPtr handle, IntPtr type, string name, ushort lang, byte[] data, uint size);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="EndUpdateResourceW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool End(IntPtr handle, [MarshalAs(UnmanagedType.Bool)] bool discard);
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="LoadLibraryExW")]
    public static extern IntPtr Load(string file, IntPtr reserved, uint flags);
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="FindResourceW")]
    public static extern IntPtr Find(IntPtr module, string name, IntPtr type);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="SizeofResource")]
    public static extern uint Size(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="LoadResource")]
    public static extern IntPtr LoadData(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", ExactSpelling=true, EntryPoint="LockResource")]
    public static extern IntPtr Lock(IntPtr resource);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="FreeLibrary")]
    [return: MarshalAs(UnmanagedType.Bool)]
    public static extern bool Free(IntPtr module);
}
'@
    $type = [IntPtr]10
    $handle = [BloodEditReleaseResources]::Begin($exe, $false)
    if ($handle -eq [IntPtr]::Zero) { throw 'BeginUpdateResource failed' }
    $committing = $false
    try {
        foreach ($entry in $notices.GetEnumerator()) {
            $bytes = [IO.File]::ReadAllBytes($entry.Value)
            if ($bytes.Length -eq 0 -or -not [BloodEditReleaseResources]::Update($handle, $type, $entry.Key, 0, $bytes, [uint32]$bytes.Length)) {
                throw "Unable to embed $($entry.Key)"
            }
        }
        $committing = $true
        if (-not [BloodEditReleaseResources]::End($handle, $false)) { throw 'EndUpdateResource failed' }
    } finally {
        if (-not $committing) { $null = [BloodEditReleaseResources]::End($handle, $true) }
    }
    # LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE: no execution.
    $module = [BloodEditReleaseResources]::Load($exe, [IntPtr]::Zero, 0x60)
    if ($module -eq [IntPtr]::Zero) { throw 'Unable to map EXE resources' }
    try {
        foreach ($entry in $notices.GetEnumerator()) {
            $resource = [BloodEditReleaseResources]::Find($module, $entry.Key, $type)
            if ($resource -eq [IntPtr]::Zero) { throw "Missing embedded notice $($entry.Key)" }
            $length = [BloodEditReleaseResources]::Size($module, $resource)
            $data = [BloodEditReleaseResources]::LoadData($module, $resource)
            if ($data -eq [IntPtr]::Zero -or $length -eq 0) { throw "Unable to read $($entry.Key)" }
            $pointer = [BloodEditReleaseResources]::Lock($data)
            if ($pointer -eq [IntPtr]::Zero) { throw "Unable to lock $($entry.Key)" }
            $actual = [byte[]]::new([int]$length)
            [Runtime.InteropServices.Marshal]::Copy($pointer, $actual, 0, $actual.Length)
            $expected = [IO.File]::ReadAllBytes($entry.Value)
            if ([Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($actual)) -ne
                [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($expected))) {
                throw "Embedded notice mismatch $($entry.Key)"
            }
            Write-Host "Verified embedded notice $($entry.Key)"
        }
    } finally { $null = [BloodEditReleaseResources]::Free($module) }
    # Verify the exact file to be published can run its version probe after stamping.
    $start = [Diagnostics.ProcessStartInfo]::new($exe)
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.ArgumentList.Add('--version')
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit(15000)) { $process.Kill(); throw 'Version probe timed out' }
        $banner = $process.StandardOutput.ReadToEnd().Trim()
        if ($process.ExitCode -ne 0 -or $banner -ne "BloodEdit $Version (Blood 0.0.23)") {
            throw "Final executable version probe failed. $banner $($process.StandardError.ReadToEnd())"
        }
    } finally { $process.Dispose() }
    $hash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText((Join-Path $out 'SHA256SUMS.txt'), "$hash  BloodEdit-windows-x64.exe`n", [Text.Encoding]::ASCII)
    Write-Host "Verified standalone EXE: $hash"
} finally { Pop-Location }
