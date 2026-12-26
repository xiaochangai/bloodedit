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
    # Keep native calls and Win32 BOOL/HRESULT handling inside managed C#.
    # PowerShell 7's dynamic binder can mis-handle a P/Invoke BOOL return.
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;

public static class BloodEditReleaseResources {
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="BeginUpdateResourceW")]
    private static extern IntPtr Begin(string file, [MarshalAs(UnmanagedType.Bool)] bool deleteExisting);
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="UpdateResourceW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool Update(IntPtr handle, IntPtr type, string name, ushort lang, byte[] data, uint size);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="EndUpdateResourceW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool End(IntPtr handle, [MarshalAs(UnmanagedType.Bool)] bool discard);
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="LoadLibraryExW")]
    private static extern IntPtr Load(string file, IntPtr reserved, uint flags);
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode, SetLastError=true, EntryPoint="FindResourceW")]
    private static extern IntPtr Find(IntPtr module, string name, IntPtr type);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="SizeofResource")]
    private static extern uint Size(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="LoadResource")]
    private static extern IntPtr LoadData(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", ExactSpelling=true, EntryPoint="LockResource")]
    private static extern IntPtr Lock(IntPtr resource);
    [DllImport("kernel32.dll", ExactSpelling=true, SetLastError=true, EntryPoint="FreeLibrary")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool Free(IntPtr module);

    private static Win32Exception WinError(string operation) {
        return new Win32Exception(Marshal.GetLastWin32Error(), operation);
    }
    private static void VerifyResource(IntPtr module, IntPtr type, string name, byte[] expected) {
        IntPtr resource = Find(module, name, type);
        if (resource == IntPtr.Zero) throw WinError("FindResource: " + name);
        uint length = Size(module, resource);
        if (length != expected.Length) throw new InvalidDataException("Resource length mismatch: " + name);
        IntPtr loaded = LoadData(module, resource);
        if (loaded == IntPtr.Zero) throw WinError("LoadResource: " + name);
        IntPtr pointer = Lock(loaded);
        if (pointer == IntPtr.Zero) throw new InvalidDataException("LockResource: " + name);
        byte[] actual = new byte[expected.Length];
        Marshal.Copy(pointer, actual, 0, actual.Length);
        for (int i = 0; i < actual.Length; i++)
            if (actual[i] != expected[i]) throw new InvalidDataException("Resource bytes mismatch: " + name);
        Console.WriteLine("Verified embedded resource " + name);
    }
    private static byte[] ReadManifest(string file) {
        IntPtr module = Load(file, IntPtr.Zero, 0x60);
        if (module == IntPtr.Zero) throw WinError("Load original EXE data");
        try {
            IntPtr resource = Find(module, "#1", new IntPtr(24));
            if (resource == IntPtr.Zero) throw WinError("Find original manifest");
            uint length = Size(module, resource);
            if (length == 0 || length > 1048576) throw new InvalidDataException("Invalid manifest size");
            IntPtr loaded = LoadData(module, resource);
            if (loaded == IntPtr.Zero) throw WinError("Load original manifest");
            IntPtr pointer = Lock(loaded);
            if (pointer == IntPtr.Zero) throw new InvalidDataException("Lock original manifest");
            byte[] actual = new byte[(int)length];
            Marshal.Copy(pointer, actual, 0, actual.Length);
            return actual;
        } finally {
            if (!Free(module)) throw WinError("Free original EXE data");
        }
    }
    public static void StampAndVerify(string source, string file, string[] names, string[] paths) {
        if (names.Length != paths.Length || names.Length == 0) throw new ArgumentException("Notice list mismatch");
        byte[][] notices = new byte[paths.Length][];
        for (int i = 0; i < paths.Length; i++) {
            notices[i] = File.ReadAllBytes(paths[i]);
            if (notices[i].Length == 0) throw new InvalidDataException("Empty notice: " + names[i]);
        }
        byte[] manifest = ReadManifest(source);
        IntPtr type = new IntPtr(10); // RT_RCDATA
        IntPtr handle = Begin(file, false);
        if (handle == IntPtr.Zero) throw WinError("BeginUpdateResource");
        try {
            for (int i = 0; i < names.Length; i++) {
                if (!Update(handle, type, names[i], 0, notices[i], (uint)notices[i].Length))
                    throw WinError("UpdateResource: " + names[i]);
            }
            bool saved = End(handle, false);
            handle = IntPtr.Zero; // EndUpdateResource consumes the handle.
            if (!saved) throw WinError("EndUpdateResource");
        } finally {
            if (handle != IntPtr.Zero) End(handle, true);
        }
        // Map as data/image resource only: do not execute the EXE.
        IntPtr module = Load(file, IntPtr.Zero, 0x60);
        if (module == IntPtr.Zero) throw WinError("LoadLibraryEx data file");
        try {
            for (int i = 0; i < names.Length; i++) VerifyResource(module, type, names[i], notices[i]);
            // The mt.exe-embedded manifest must still be byte-for-byte intact.
            VerifyResource(module, new IntPtr(24), "#1", manifest);
        } finally {
            if (!Free(module)) throw WinError("FreeLibrary data file");
        }
    }
}
'@
    [BloodEditReleaseResources]::StampAndVerify($source, $exe, [string[]]@($notices.Keys), [string[]]@($notices.Values))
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
