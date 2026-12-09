#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Set boot arguments in the matched Crown RAM test Image copy."""

import argparse
import json
from pathlib import Path
from tempfile import NamedTemporaryFile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('config', type=Path)
    parser.add_argument('cmdline', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()

    if args.image.resolve() == args.output.resolve():
        parser.error('the test image must have a separate output path')
    config = args.config.read_text().splitlines()
    if 'CONFIG_CMDLINE_FORCE=y' not in config:
        parser.error('the matched kernel does not force its build-time command line')
    command = [line.partition('=')[2] for line in config if line.startswith('CONFIG_CMDLINE=')]
    if len(command) != 1:
        parser.error('expected one CONFIG_CMDLINE entry')
    original = json.loads(command[0]).encode('ascii')
    replacement = args.cmdline.read_text().strip().encode('ascii')
    if not replacement or len(replacement) > len(original) or any(c < 32 or c > 126 for c in replacement):
        parser.error('the one-line test command line must fit in the original slot')

    image = args.image.read_bytes()
    if image[0x38:0x3c] != b'ARM\x64':
        parser.error('expected an uncompressed arm64 kernel Image')
    slot = original + b'\0'
    if image.count(slot) != 2:
        parser.error('expected both Crown command line copies in the matched Image')
    patched = image.replace(slot, replacement.ljust(len(slot), b'\0'))
    with NamedTemporaryFile(dir=args.output.parent, prefix='.crown-image-', delete=False) as handle:
        temporary = Path(handle.name)
        try:
            handle.write(patched)
            handle.close()
            temporary.replace(args.output)
        finally:
            temporary.unlink(missing_ok=True)


if __name__ == '__main__':
    main()
