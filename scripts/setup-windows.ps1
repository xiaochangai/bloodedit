#Requires -Version 7.0
# Extract only the pinned release. No installer, registry or PATH changes.
param([string]$ArchivePath)
$ErrorActionPreference = 'Stop'
$tools = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\.tools'))
$dest = Join-Path $tools 'windows'
if (Test-Path -LiteralPath $dest) {
    throw "Already exists: $dest. Keep the existing toolchain or move it aside first."
}
$stage = Join-Path $tools ([guid]::NewGuid().ToString())
$null = [IO.Directory]::CreateDirectory($stage)
try {
    $zip = Join-Path $stage 'blood.zip'
    if ($ArchivePath) {
        Copy-Item -LiteralPath $ArchivePath -Destination $zip
    } else {
        $url = 'https://github.com/anomalyco/blood/releases/download/v0.0.23/blood-0.0.23-windows-x86_64.zip'
        Invoke-WebRequest -Uri $url -OutFile $zip
    }
    if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne '5db3eb5c56217271f373b0000e5e6f8943a2eb22bf043af9d9da8aa95a2869dc') {
        throw 'Blood 0.0.23 SHA-256 mismatch'
    }
    $root = Join-Path $stage 'payload'
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, $root)
    foreach ($file in 'bin\blood.exe', 'share\blood\std-store\sysroot.k2', '.blood-proof-mtimes') {
        if (-not [IO.File]::Exists((Join-Path $root $file))) { throw "ZIP missing $file" }
    }

    # v0.0.23 tools/install/install.ps1 stores exact UTC ticks in ZIP entry order.
    # Normal extraction rounds the certified std-store proof timestamps.
    $archive = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        $times = [IO.BinaryReader]::new($archive.GetEntry('.blood-proof-mtimes').Open())
        try {
            foreach ($entry in $archive.Entries) {
                if ($entry.Name -and $entry.FullName -match '^share/blood/std-store/k2-std/[0-9a-f]+/proofs/') {
                    $utc = [datetime]::new($times.ReadInt64(), [DateTimeKind]::Utc)
                    [IO.File]::SetLastWriteTimeUtc([IO.Path]::Combine($root, $entry.FullName), $utc)
                }
            }
            if ($times.BaseStream.ReadByte() -ne -1) { throw 'Unexpected proof metadata length' }
        } finally {
            $times.Dispose()
        }
    } finally {
        $archive.Dispose()
    }
    [IO.Directory]::Move($root, $dest)
    Write-Host "Extracted Blood 0.0.23 to $dest"
} finally {
    Remove-Item -Recurse -Force -LiteralPath $stage
}
