#!/usr/bin/env python3
"""Prepare the accepted Crown PIO host from the pinned Linux 7.1 MMC source."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

MODULE = Path(__file__).parents[1] / 'devices/samsung-crownlte/modules/sd'


def prepare(kernel, output):
    source = kernel / 'drivers/mmc/host'
    expected = json.loads((MODULE / 'linux-source.json').read_text())
    for name, digest in expected.items():
        if hashlib.sha256((source/name).read_bytes()).hexdigest() != digest:
            raise ValueError('Linux MMC source changed; review Crown adaptation: ' + name)
    if output.exists():
        raise ValueError('Output already exists')
    output.mkdir(parents=True)
    for name in ('board.c', 'Makefile', 'rename.h', 'crown-sd-policy.h'):
        shutil.copyfile(MODULE/name, output/name)
    for name in ('dw_mmc.h', 'dw_mmc-pltfm.h'):
        shutil.copyfile(source/name, output/name)
    shutil.copyfile(source/'dw_mmc.c', output/'core.c')
    subprocess.run(['patch', '--batch', '--forward', '--no-backup-if-mismatch',
                    str(output/'core.c'), str(MODULE/'core.patch')], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--kernel-source', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    prepare(args.kernel_source.resolve(), args.output.resolve())
    print('CROWN_SD_SOURCE_PREPARED_NO_MODULE_LOADED')
