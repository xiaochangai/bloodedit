#!/bin/bash
# Experimental Windows 11 x64 preview. Static checks only, NOT runtime-tested.
# Run on macOS arm64 with the two archives listed in VERIFICATION.md.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD"
export LC_ALL=C PATH=/usr/bin:/bin
[[ "$(uname -sm)" == "Darwin arm64" ]] || { echo "Expected macOS arm64" >&2; exit 1; }

archives="$root/.tools/preview"
blood_archive="$archives/blood-0.0.23-macos-arm64.tar.gz"
zig_archive="$archives/zig-aarch64-macos-0.17.1.tar.xz"
shasum -a 256 -c - <<EOF
f211878a859e2c230a952092a10b07979783afc18d68ab321f4ea927c3e34355  $blood_archive
75f1bc7a1e9852f17ec9a0c1895f767c4ec56d46bc8a834920eece1d0359dd8d  $zig_archive
EOF

mkdir -p build
work=$(mktemp -d "$root/build/preview.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
# Blood requires its cache outside the checkout. Bound the source snapshot
# with an empty checkout marker so all temporary data stays under build/.
mkdir -p "$work/source/.git" "$work/cache"
cp -R package.blood src native "$work/source/"
cd "$work/source"
unset BLOOD_STD_STORE BLOOD_DB BLOOD_CPU ZIG_LIB_DIR
export BLOOD_CACHE_DIR="$work/cache" BLOOD_NO_VERDICT_CACHE=1 BLOOD_CC=/usr/bin/clang
export TMPDIR="$work" ZIG_LOCAL_CACHE_DIR="$work/local" ZIG_GLOBAL_CACHE_DIR="$work/global"
mkdir "$work/blood"
tar -xzf "$blood_archive" -C "$work/blood"
tar -xf "$zig_archive" -C "$work"
blood="$work/blood/blood"
zig="$work/zig-aarch64-macos-0.17.1/zig"
"$blood" --version
"$zig" version
"$blood" build bloodedit.main --release --target x86_64-pc-windows-msvc --emit ir -o "$work/ir"

# Retarget Blood's Windows IR, retaining the release CPU baseline and 8 MiB stack.
cd "$work"
mkdir obj
cd obj
/usr/bin/clang --target=x86_64-windows-gnu -march=x86-64-v3 -O3 -ffp-contract=off \
    -Wno-override-module -ffunction-sections -fdata-sections -faddrsig \
    -Werror=frame-larger-than -c ../ir/*.ll
cd ..
# Embed the same RT_MANIFEST resource (ID 1) as the supported mt.exe step.
cp source/native/bloodedit.manifest .
cp source/native/bloodedit-preview.rc preview.rc
"$zig" rc preview.rc preview.res
"$zig" cc -target x86_64-windows-gnu -O2 -std=c11 -Wall -Wextra -Werror \
    -c source/native/win32_bridge.c -o bridge.o
"$zig" cc -target x86_64-windows-gnu -O2 -s -Wl,--subsystem,windows -Wl,--gc-sections \
    -Wl,--stack,8388608 -o preview.exe obj/*.o bridge.o preview.res \
    -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid -ladvapi32 \
    -lbcrypt -lws2_32 -lapi-ms-win-core-synch-l1-2-0

# Only stage the exact image whose imports and dynamic lookups were reviewed.
objdump -p preview.exe > headers.txt
grep -F 'file format coff-x86-64' headers.txt
grep -E '^Magic +020b.*PE32\+' headers.txt
grep -E '^Subsystem +00000002.*Windows GUI' headers.txt
grep -E '^Entry d 0+ 0+ Delay Import Directory' headers.txt
grep 'DLL Name:' headers.txt
echo "50f256954e07887fd5c2df01a9888202144e669fac4f2be64e3ce44561e4a5b6  preview.exe" | shasum -a 256 -c -
cd "$root"
mkdir -p dist
out=dist/bloodedit-0.2.2-windows-x64-preview.exe
mv "$work/preview.exe" "$out"
echo "Experimental Zig/MinGW build, NOT runtime-tested. Use disposable files only."
shasum -a 256 "$out"
