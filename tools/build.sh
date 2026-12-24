#!/bin/bash
# Local, offline cross-build. The toolchain lives outside this repository.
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
flags=("-specs=$work/musl.specs" -std=c11 -D_GNU_SOURCE -mcpu=arm1136j-s -marm
       -mfloat-abi=soft -mno-unaligned-access -Os -Wall -Wextra -Werror
       -ffunction-sections -fdata-sections -fno-common -I"$root/src"
       -static -no-pie -Wl,--gc-sections,--build-id=none -s)
core=("$root"/src/{action,audio,classics,draw,gallery,grid,homelab,keys,logic,shell,skyline,sound,state,touch}.c)
full=("${core[@]}" "$root/src/phone.c" "$root/src/runtime.c" "$root/src/freedoom.c" "$root/src/hw_extra.c")
for name in arcade repeat; do
    "$cc" "${flags[@]}" "${full[@]}" -o "$name"
done
cmp arcade repeat
test "$(wc -c < arcade)" -lt 1048576
arm-linux-gnueabi-readelf -A arcade > attributes
grep -q 'Tag_CPU_arch: v6$' attributes
if grep -Eq 'Tag_CPU_unaligned_access: v6|Tag_ABI_VFP_args' attributes; then exit 3; fi
if arm-linux-gnueabi-readelf -l arcade | grep -Eq 'INTERP|DYNAMIC'; then exit 4; fi
arm-linux-gnueabi-size arcade
echo "PASS static ARMv6 executable built twice, byte-identical"
"$cc" "${flags[@]}" -DTEST "${core[@]}" "$root/tests/check.c" -o tests
timeout 45 "$QEMU" -cpu arm1136 ./tests
python3 -IB "$root/tools/frames.py"
"$cc" "${flags[@]}" -DLAB "${full[@]}" -o lab
python3 -IB "$root/tests/phone.py" ./lab
python3 -IB "$root/tests/handoff.py" ./lab
mkdir cp9971-arcade
install -m 755 arcade cp9971-arcade/arcade
install -m 644 "$root/LICENSE" cp9971-arcade/LICENSE
install -m 644 "$sysroot/usr/share/doc/musl-dev/copyright" cp9971-arcade/MUSL.txt
install -m 644 "$root/README.md" cp9971-arcade/README.md
(cd cp9971-arcade && sha256sum arcade LICENSE MUSL.txt README.md > SHA256SUMS)
chmod 755 cp9971-arcade
chmod 644 cp9971-arcade/SHA256SUMS
tar --format=ustar --sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 --numeric-owner \
    -cf - cp9971-arcade | gzip -n -9 > cp9971-arcade-armv6.tar.gz
sha256sum cp9971-arcade-armv6.tar.gz arcade > SHA256SUMS
install -m 644 menue.png spiele.png optionen.png freedoom.png SHA256SUMS cp9971-arcade-armv6.tar.gz "$out"
install -m 755 arcade "$out/arcade"
cat SHA256SUMS
