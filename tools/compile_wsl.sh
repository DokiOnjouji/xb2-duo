#!/usr/bin/env bash
# XC2-Duo P4 JP map-preview candidate compile script (isolated tree, NOT a release;
# functional baseline 0.8.0-rc1, unchanged native/follow logic).
# Usage: bash tools/compile_wsl.sh <slug> <title_id>
#
# Reads:  plugins-p3/native/src/*.c, native/abi, build/<slug>/gen,
#         plugins-p3/follow/xc2_follow.[ch]
# Writes: $XC2_P2_WORK/<slug>/out/...   (default ~/xc2duo-p4, the independent WSL build dir)
#         and mirrors the finished artifacts into $XC2_BUILD_ROOT/<slug>/out/
#         (default plugins-p4/build-release; the archived rc1 build/ tree is never touched).
#
# Never writes outside ~/xc2duo-p4 (WSL) and plugins-p4/build (Windows workspace).
set -euo pipefail

slug="${1:?slug}"
title="${2:?title id}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NDK="${XC2_NDK:-$HOME/xc2duo-build/sdk/ndk/28.2.13676358}"
TOOLBIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="$TOOLBIN/aarch64-linux-android24-clang"
HOSTCC="$TOOLBIN/clang"
READELF="$TOOLBIN/llvm-readelf"
NM="$TOOLBIN/llvm-nm"
STRIP="$TOOLBIN/llvm-strip"
ABI="$ROOT/native/abi"
SRC_DIR="$ROOT/native/src"
BUILD_ROOT="${XC2_BUILD_ROOT:-$ROOT/build-release}"
GEN="$BUILD_ROOT/$slug/gen"
WORK="${XC2_P2_WORK:-$HOME/xc2duo-p4}"
W="$WORK/$slug"
OUT="$W/out/android-arm64-v8a"
HOST="$W/out/host"

[ -x "$CC" ] || { echo "missing NDK clang: $CC" >&2; exit 2; }
[ -d "$SRC_DIR" ] || { echo "missing source dir $SRC_DIR" >&2; exit 2; }
[ -f "$GEN/xc2_target.h" ] || { echo "missing $GEN/xc2_target.h" >&2; exit 2; }
mkdir -p "$OUT" "$HOST" "$W/logs" "$W/gen"

# Copy the generated headers and every native source into the WSL work dir, so compilation
# uses only files inside ~/xc2duo-p23 (the Windows side remains the source of truth).
rm -rf "$W/src"
mkdir -p "$W/src"
cp -a "$SRC_DIR"/. "$W/src/"
cp -a "$ABI" "$W/abi"
cp -a "$GEN"/. "$W/gen/"
if [ -d "$ROOT/native/gen" ]; then cp -a "$ROOT/native/gen"/. "$W/gen/"; fi
# target-specific headers win over anything copied from native/gen
cp -a "$GEN"/. "$W/gen/"

SRCS=()
while IFS= read -r -d '' f; do SRCS+=("$f"); done < <(find "$W/src" -maxdepth 1 -name '*.c' -print0 | sort -z)

# Inherited follow module (plugins-p23/follow, copied into the WSL work dir). The main module
# includes its xc2_follow.h and calls its API; its *.c files join the same module build.
EXTRA_INC=()
if [ -d "$ROOT/follow" ]; then
  rm -rf "$W/follow"
  mkdir -p "$W/follow"
  # Only the top-level follow module sources/headers are part of the build. Do NOT copy the
  # worker's .tools/, evidence/, tests/ or temporary downloads (they are not module code and
  # can be large / changing while another worker is running).
  for f in "$ROOT"/follow/*.h "$ROOT"/follow/*.c "$ROOT"/follow/*.cpp; do
    [ -f "$f" ] && cp -a "$f" "$W/follow/"
  done
  EXTRA_INC+=(-I"$W/follow")
  while IFS= read -r -d '' f; do SRCS+=("$f"); done < <(
    find "$W/follow" -maxdepth 1 \( -name '*.c' -o -name '*.cpp' \) -print0 | sort -z)
fi
[ "${#SRCS[@]}" -gt 0 ] || { echo "no native sources" >&2; exit 2; }
echo "[p23] work dir: $W"
echo "[p23] sources: ${SRCS[*]##*/}"
echo "[toolchain] $NDK"
echo "[compiler] $("$CC" --version | head -1)"

COMMON=(-std=c11 -O2 -fno-exceptions -fno-rtti -fvisibility=hidden -ffunction-sections -fdata-sections
        -fPIC -Wall -Wextra -Wno-unused-parameter -I"$W/abi" -I"$W/src" -I"$W/gen" "${EXTRA_INC[@]}"
        -DP1FONT_PAGE_CACHE_SLOTS=12)

echo "[compile android-arm64-v8a] ${#SRCS[@]} sources -> $OUT/$title.so"
"$CC" "${COMMON[@]}" -shared "${SRCS[@]}" \
  -Wl,--version-script="$ROOT/native/exports.map" \
  -Wl,--no-undefined -Wl,--gc-sections -Wl,--exclude-libs,ALL \
  -Wl,-z,relro,-z,now -lm -o "$OUT/$title.raw.so"
"$STRIP" --strip-all -o "$OUT/$title.so" "$OUT/$title.raw.so"
rm -f "$OUT/$title.raw.so"

echo "[verify ELF]"
"$READELF" -h "$OUT/$title.so" > "$OUT/elf-info.txt"
{
  echo "--- dynamic section ---"
  "$READELF" -d "$OUT/$title.so"
  echo "--- exported dynamic symbols ---"
  "$NM" -D --defined-only "$OUT/$title.so"
  echo "--- undefined dynamic symbols ---"
  "$NM" -D -u "$OUT/$title.so"
  echo "--- sections ---"
  "$READELF" -S "$OUT/$title.so"
} >> "$OUT/elf-info.txt" 2>&1
grep -q 'AArch64' "$OUT/elf-info.txt" || { echo 'not AArch64!' >&2; exit 3; }
for sym in eden_dsmod_get_module eden_dsmod_get_extensions; do
  "$NM" -D --defined-only "$OUT/$title.so" | grep -Eq "[[:space:]]$sym$" || {
    echo "missing exported symbol $sym" >&2; exit 4; }
done
echo "exports:"
"$NM" -D --defined-only "$OUT/$title.so"
echo "needed:"
"$READELF" -d "$OUT/$title.so" | grep -E 'NEEDED|SONAME' || true
echo "size: $(stat -c%s "$OUT/$title.so") bytes"

echo "[compile host simulator x86_64-linux-gnu] ${#SRCS[@]} sources -> $HOST/xc2_p23_host.so"
# The host simulator build is freestanding: libc entry points used by the module resolve from
# the Python process that dlopen()s it (same technique as P0). No libc headers are required by
# the module; <stdint.h>/<stddef.h>/<stdarg.h> are clang freestanding headers.
"$HOSTCC" --target=x86_64-linux-gnu "${COMMON[@]}" -ffreestanding -fno-stack-protector \
  -isystem "$ROOT/native/hostshim" \
  -shared -nostdlib "${SRCS[@]}" \
  -Wl,--version-script="$ROOT/native/exports.map" -Wl,--gc-sections \
  -o "$HOST/xc2_p23_host.so"
echo "host exports:"
"$NM" -D --defined-only "$HOST/xc2_p23_host.so"
echo "host size: $(stat -c%s "$HOST/xc2_p23_host.so") bytes"

# Mirror artifacts back into the release build tree (the archived rc1 build/ tree stays intact).
DEST="$BUILD_ROOT/$slug/out"
mkdir -p "$DEST/android-arm64-v8a" "$DEST/host"
cp -f "$OUT/$title.so" "$DEST/android-arm64-v8a/$title.so"
cp -f "$OUT/elf-info.txt" "$DEST/android-arm64-v8a/elf-info.txt"
cp -f "$HOST/xc2_p23_host.so" "$DEST/host/xc2_p23_host.so"
echo "[done] $slug"
