"""Prepare an experimental Note9 boot menu without writing any device.

Private boot payloads are copied only to a newly-created output directory.
This program does not build a kernel or change its peripheral module ABI.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys

ZTOS = '943ebfd424f695559e022779bb58267542e6dfb8eeb3295a07bd19ace5ba81fb'
ANDROID = '0248031a15bd46003e50a584b297318336f1041b8958c3bb5b76cc19fc88556b'
LOADER_REF = 'bcee6014fc2e44a4c4f1c34bca0a880d4b543ec3'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def parts(data):
    if len(data) < 2048 or data[:8] != b'ANDROID!' or struct.unpack_from('<I', data, 36)[0] != 2048:
        raise ValueError('unsupported Android boot header')
    offset, result = 2048, {}
    for name, field in [('kernel', 8), ('ramdisk', 16), ('second', 24), ('dt', 40)]:
        size = struct.unpack_from('<I', data, field)[0]
        part = data[offset:offset + size]
        if len(part) != size:
            raise ValueError('truncated ' + name)
        result[name] = part
        offset += (size + 2047) // 2048 * 2048
    return result


def replace(path, before, after):
    text = path.read_text()
    if text.count(before) != 1:
        raise ValueError('source anchor mismatch: ' + str(path))
    path.write_text(text.replace(before, after), newline='\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--loader-repo', type=Path, required=True)
    ap.add_argument('--ztos-boot', type=Path, required=True)
    ap.add_argument('--android-boot', type=Path, required=True)
    ap.add_argument('--ztos-dtb', type=Path, required=True)
    ap.add_argument('--ztos-source', type=Path, required=True)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    repo = args.loader_repo.resolve()
    ref = subprocess.check_output(['git', '-C', str(repo), 'rev-parse', 'HEAD'], text=True).strip()
    if ref != LOADER_REF or subprocess.check_output(['git', '-C', str(repo), 'status', '--porcelain']):
        ap.error('uniLoader repository must be clean at ' + LOADER_REF)
    zblob, ablob = args.ztos_boot.read_bytes(), args.android_boot.read_bytes()
    if sha(zblob) != ZTOS or sha(ablob) != ANDROID:
        ap.error('inputs differ from the accepted ztOS or original Android BOOT')
    z, a = parts(zblob), parts(ablob)
    if z['dt'] != a['dt'] or z['second'] or a['second']:
        ap.error('Samsung device-tree table must match both accepted boot images')
    dt = args.ztos_dtb.read_bytes()
    dt_offset = z['kernel'].find(dt)
    headers = [i for i in range(0, len(z['kernel']) - 64, 4096)
               if z['kernel'][i + 56:i + 60] == b'ARMd']
    if headers != [49152] or dt_offset != 27074560 or len(dt) != 20920:
        ap.error('accepted ztOS loader layout changed')
    image = z['kernel'][headers[0]:dt_offset]
    if a['kernel'][56:60] != b'ARMd' or not a['ramdisk'] or len(a['kernel']) > 64 * 1024**2:
        ap.error('Android must contain an uncompressed arm64 kernel and ramdisk')
    # Preserve the accepted Image, including its harmless linker alignment.
    agzip = gzip.compress(a['kernel'], compresslevel=6, mtime=0)
    if gzip.decompress(agzip) != a['kernel']:
        ap.error('Android compression readback failed')
    out = args.output.resolve()
    if out.exists():
        ap.error('output directory already exists; choose a fresh directory')
    source = repo / 'bootloader/uniLoader'
    shutil.copytree(source, out)
    # Git for Windows can check source out with CRLF. Kbuild requires LF.
    for p in out.rglob('*'):
        if p.is_file():
            b = p.read_bytes()
            if b'\0' not in b and b'\r\n' in b:
                p.write_bytes(b.replace(b'\r\n', b'\n'))
    tools = Path(__file__).resolve().parent
    for name in ['crown-menu.c', 'crown-display.h', 'crown-board.h', 'inflate.c', 'inflate.h', 'puff.c', 'puff.h', 'setjmp.h']:
        (out / 'main' / name).write_bytes((tools / name).read_bytes().replace(b'\r\n', b'\n'))
    (out / 'main/payload.h').write_text(
        f'#define CROWN_ANDROID_KERNEL_SIZE {len(a["kernel"])}UL\n'
        f'#define CROWN_ANDROID_GZIP_SIZE {len(agzip)}UL\n'
        f'#define CROWN_ANDROID_RAMDISK_SIZE {len(a["ramdisk"])}UL\n', newline='\n')
    blob = out / 'blob'
    blob.mkdir(exist_ok=True)
    for name, b in {'Image': image, 'dtb': dt, 'ramdisk': gzip.compress(b'', mtime=0),
                    'android-kernel.gz': agzip, 'android-ramdisk': a['ramdisk'],
                    'android-dt.img': a['dt'], 'android-header.img': ablob[:2048]}.items():
        (blob / name).write_bytes(b)
    replace(out / 'arch/aarch64/start.S', 'ENTRY(_start)\n', 'ENTRY(_start)\n\tmov x19, x0 /* Preserve sboot dynamic FDT across setup. */\n')
    replace(out / 'arch/aarch64/start.S', '\tbl main\n', '\tmov x3, x19\n\tbl main\n')
    replace(out / 'main/main.c', 'void main(void* dt, void* kernel, void* ramdisk)',
            'void crown_boot_menu(void **dt, void *sboot_fdt);\n\nvoid main(void* dt, void* kernel, void* ramdisk, void* sboot_fdt)')
    replace(out / 'main/main.c', '\tboot_kernel(dt, kernel, ramdisk);',
            '\tcrown_boot_menu(&dt, sboot_fdt);\n\tboot_kernel(dt, kernel, ramdisk);')
    with (out / 'main/Makefile').open('a', newline='\n') as f:
        f.write('\nobj-y += crown-menu.o inflate.o puff.o\nccflags-y += -I$(srctree)/main\n')
    replace(out / 'arch/aarch64/linker.lds.S', 'INPUT(DTB_PATH)',
            'INPUT(DTB_PATH)\nINPUT(blob/android-kernel.gz)\nINPUT(blob/android-ramdisk)')
    replace(out / 'arch/aarch64/linker.lds.S', '\t.rodata ALIGN(8) : {',
            '\t.android_kernel ALIGN(4096) : {\n\t\tandroid_kernel = .;\n\t\tblob/android-kernel.gz\n\t\tandroid_kernel_end = .;\n\t}\n'
            '\t.android_ramdisk ALIGN(4096) : {\n\t\tandroid_ramdisk = .;\n\t\tblob/android-ramdisk\n\t\tandroid_ramdisk_end = .;\n\t}\n\n\t.rodata ALIGN(8) : {')
    replace(out / 'arch/aarch64/linker.lds.S', '\t\t. = . + 4096;', '\t\t. = . + 65536;')
    # The existing recovery watchdog protection is required for every target.
    subprocess.run([sys.executable, str(args.ztos_source / 'kernel/uniloader-failsafe.py'),
                    str(out / 'board/samsung/board-starlte.c'), '0x12345674'], check=True)
    replace(out / 'board/samsung/board-starlte.c', '.name = "samsung-starlte"', '.name = "samsung-crownlte"')
    for name in ['mkboot.py', 'boot_parts.py']:
        (out / name).write_bytes((repo / 'scripts/build' / name).read_bytes().replace(b'\r\n', b'\n'))
    report = {'experimental': True, 'hardware_accepted': False, 'uniloader_ref': LOADER_REF,
              'ztos_boot_sha256': ZTOS, 'android_boot_sha256': ANDROID,
              'ztos_kernel_sha256': sha(image), 'ztos_kernel_bytes': len(image),
              'android_kernel_sha256': sha(a['kernel']), 'android_kernel_bytes': len(a['kernel']),
              'android_gzip_sha256': sha(agzip), 'android_gzip_bytes': len(agzip),
              'android_ramdisk_sha256': sha(a['ramdisk']), 'android_ramdisk_bytes': len(a['ramdisk']),
              'default': 'ztos', 'timeout_seconds': 8, 'recovery_preserved': True}
    (out / 'payload.json').write_text(json.dumps(report, indent=2) + '\n', newline='\n')
    (out / 'build.sh').write_text('''#!/bin/sh
set -eu
cd "$(dirname "$0")"
make ARCH=aarch64 CROSS_COMPILE= star2lte_defconfig
make ARCH=aarch64 CROSS_COMPILE= -j2
python3 mkboot.py --ref blob/android-header.img --kernel uniLoader --ramdisk blob/ramdisk --dt blob/android-dt.img -o crownlte-dualboot.img
python3 - <<'PY'
from pathlib import Path
import hashlib,json,subprocess
p=Path('crownlte-dualboot.img');b=p.read_bytes()
assert len(b)<57671680 and b[:8]==b'ANDROID!' and b.endswith(b'SEANDROIDENFORCE')
symbols={line.split()[2]:int(line.split()[0],16) for line in subprocess.check_output(['nm','uniLoader.o'],text=True).splitlines() if len(line.split())==3}
# Samsung's dynamic FDT was captured at 0x8a000000 in the first test.
assert symbols['_reloc_size']%16==0 and 0x87000000+symbols['_reloc_size']<0x8a000000
r=json.loads(Path('payload.json').read_text());r.update(image_sha256=hashlib.sha256(b).hexdigest(),image_bytes=len(b),reloc_size=symbols['_reloc_size'])
Path('build-result.json').write_text(json.dumps(r,indent=2)+'\\n')
print('EXPERIMENTAL_BOOT_IMAGE_BUILT_NOT_INSTALLED',r['image_sha256'],len(b))
PY
''', newline='\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
