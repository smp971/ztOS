#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
kernel=$(realpath "${1:?pass the running Crown kernel Image}")
tree=$(realpath "${2:?pass the live Crown FDT}")
busybox=$(realpath "${3:?pass static ARM64 BusyBox}")
mkdir -p "${4:?pass the output directory}"
out=$(realpath "$4")
dtc=${DTC:-dtc}
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
readelf -h "$busybox" | grep 'Machine:.*AArch64' >/dev/null
if readelf -l "$busybox" | grep INTERP >/dev/null; then
    echo 'BusyBox must be statically linked' >&2
    exit 1
fi

python3 - "$dtc" "$tree" "$out/crownlte.dtb" <<'PY'
import re
import subprocess
import sys

dtc, tree, output = sys.argv[1:]
source = subprocess.check_output([dtc, '-q', '-I', 'dtb', '-O', 'dts', tree], text=True)
if '"samsung,crownlte"' not in source:
    sys.exit('Expected a live SM-N960F tree')

# Keep the next hardware watchdog reset on the normal ztOS boot path.
source, changed = re.subn(r'(?<=0x1406080c )0x12345674(?= )', '0x12345670', source)
if changed != 1:
    sys.exit('Expected the verified Crown fallback write')

def include_clean_shutdown(match):
    node = re.sub(r'\n[\t ]*max-reason = <[^>]+>;', '', match[0])
    return node[:-2] + '\tmax-reason = <4>;\n\t\t};'

source, changed = re.subn(r'ramoops@fed10000\s+\{[^}]+\};', include_clean_shutdown, source)
if changed != 1:
    sys.exit('Expected the verified Crown ramoops reservation')

subprocess.run([dtc, '-q', '-I', 'dts', '-O', 'dtb', '-o', output, '-'],
               input=source, text=True, check=True)
PY

install -Dm755 "$busybox" "$stage/bin/busybox"
install -m755 "$here/ram-init" "$stage/init"
cp -a "$here/overlay" "$stage/mobian-test"
(
    cd "$stage"
    find . -print0 | LC_ALL=C sort -z | cpio --null --quiet --owner=0:0 -o -H newc | gzip -n
) >"$out/mobian.cpio.gz.new"
mv "$out/mobian.cpio.gz.new" "$out/mobian.cpio.gz"
install -m644 "$kernel" "$out/Image"
(
    cd "$out"
    sha256sum Image crownlte.dtb mobian.cpio.gz
) >"$out/probe.sha256"
