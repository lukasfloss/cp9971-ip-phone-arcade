#!/bin/bash
# Local, offline cross-build for the CP-9971 Game Boy / GBC emulator (gnuboy).
set -euo pipefail
export LC_ALL=C SOURCE_DATE_EPOCH=1797897600
root=$(cd "$(dirname "$0")/.." && pwd)
sysroot=$(realpath "${MUSL_ROOT:?set MUSL_ROOT to the unpacked armel musl-dev root}")
spec=$sysroot/usr/lib/arm-linux-musleabi/musl-gcc.specs
test -r "$spec"
export QEMU=${QEMU:-qemu-arm}
cc=${CC_ARM:-arm-linux-gnueabi-gcc}
out=${1:-$root/dist}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$out"
out=$(realpath "$out")
cd "$work"
sed "s@/usr/@$sysroot/usr/@g" "$spec" > musl.specs
flags=("-specs=$work/musl.specs" -DIS_LITTLE_ENDIAN -mcpu=arm1136j-s -marm
       -mfloat-abi=soft -mno-unaligned-access -O2 -Wno-unused-result -Wno-pointer-sign
       -ffunction-sections -fdata-sections -fno-common
       -I"$root/gbc/core" -I"$root/gbc/core/xz"
       -static -no-pie -Wl,--gc-sections,--build-id=none -s)
srcs=("$root/gbc/cp9971_sys.c" "$root"/gbc/core/*.c "$root"/gbc/core/xz/*.c)
for name in gbc repeat; do
    "$cc" "${flags[@]}" "${srcs[@]}" -o "$name"
done
cmp gbc repeat
test "$(wc -c < gbc)" -lt 524288
arm-linux-gnueabi-readelf -A gbc > attributes
grep -q 'Tag_CPU_arch: v6$' attributes
if grep -Eq 'Tag_CPU_unaligned_access: v6|Tag_ABI_VFP_args' attributes; then exit 3; fi
if arm-linux-gnueabi-readelf -l gbc | grep -Eq 'INTERP|DYNAMIC'; then exit 4; fi
arm-linux-gnueabi-size gbc
echo "PASS static ARMv6 GBC executable built twice, byte-identical"
python3 -IB "$root/gbc/test_gbc.py" "$work/gbc"
install -m 755 gbc "$out/gbc"
install -m 644 "$root/gbc/core/COPYING" "$out/GBC-GPL-2.0.txt"
install -m 644 "$root/LICENSE" "$out/LICENSE"
(cd "$out" && sha256sum gbc)
