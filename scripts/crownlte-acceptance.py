#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Record hardware acceptance for a specific Note9 build. Run on the Note9."""

import argparse
import hashlib
import json
import platform
import re
import subprocess
from datetime import datetime, timezone
from pathlib import Path
from uuid import UUID

BUILD_KEYS = ('source_commit', 'repository', 'workflow_run', 'workflow_attempt')
OBSERVATIONS = (
    'cold_boot', 'touch', 'graphics', 'incoming_call', 'outgoing_call',
    'playback_and_microphone', 'wifi_lte_failover', 'sd_read_write', 'suspend_resume',
)
BUILD_MARKER = Path('/etc/ztos/crownlte-build.json')
KIT = Path('/run/ztos-host/unencrypted/ztos/crownlte-connectivity-kit.tar.gz')


def build_matches(installed, expected):
    return all(isinstance(expected.get(key), str) and expected[key] and
               installed.get(key) == expected[key] for key in BUILD_KEYS)


def accepted(report):
    root_hash = report['root_image_sha256']
    return (report['build_matches'] and report['boot_changed'] and
            isinstance(root_hash, str) and re.fullmatch(r'[0-9a-f]{64}', root_hash) is not None and
            report['boot_partition_sha256'] is not None and report['hardware_kit_sha256'] is not None and
            report['failed_service_count'] == 0 and
            all(report['observed'][name] == 'pass' for name in OBSERVATIONS))


def parse_observations(values):
    observed = dict.fromkeys(OBSERVATIONS, 'pending')
    for spec in values:
        name, _, result = spec.partition('=')
        if name not in observed or result not in ('pass', 'fail') or observed[name] != 'pending':
            raise ValueError(f'Invalid or repeated observation {spec!r}')
        observed[name] = result
    return observed


def digest(path):
    try:
        with path.open('rb') as stream:
            return hashlib.file_digest(stream, 'sha256').hexdigest()
    except OSError:
        return None


def failed_services():
    try:
        result = subprocess.run(['systemctl', 'list-units', '--type=service', '--state=failed',
                                 '--no-legend', '--plain', '--no-pager'], text=True, capture_output=True,
                                check=True, timeout=8)
    except (OSError, subprocess.SubprocessError):
        return None
    return len(result.stdout.splitlines())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-info', type=Path, help='BUILD-INFO.json from the selected rootfs artifact')
    parser.add_argument('--previous-boot-id', type=UUID, help='boot ID recorded before the cold-boot test')
    parser.add_argument('--observed', action='append', default=[], metavar='CHECK=pass|fail',
                        help='repeat for the physically tested checks: ' + ', '.join(OBSERVATIONS))
    parser.add_argument('--require-accepted', action='store_true')
    args = parser.parse_args()
    try:
        observed = parse_observations(args.observed)
        expected = json.loads(args.build_info.read_text()) if args.build_info else {}
        installed = json.loads(BUILD_MARKER.read_text()) if BUILD_MARKER.is_file() else {}
        if not isinstance(expected, dict) or not isinstance(installed, dict):
            raise ValueError('Expected JSON objects for the build metadata')
    except (OSError, ValueError) as error:
        parser.error(str(error))
    compatible = Path('/proc/device-tree/compatible')
    if not compatible.is_file() or b'samsung,crownlte' not in compatible.read_bytes().split(b'\0'):
        parser.error('This report must be collected on the Galaxy Note9 crownlte')
    boot_id = UUID(Path('/proc/sys/kernel/random/boot_id').read_text().strip())
    report = {
        'device': 'samsung-crownlte', 'collected_utc': datetime.now(timezone.utc).isoformat(),
        'kernel': platform.release(), 'boot_id': str(boot_id),
        'boot_changed': args.previous_boot_id is not None and args.previous_boot_id != boot_id,
        'installed_build': {key: installed.get(key) for key in BUILD_KEYS},
        'expected_build': {key: expected.get(key) for key in BUILD_KEYS},
        'root_image_sha256': expected.get('root_image_sha256'),
        'build_matches': build_matches(installed, expected),
        'boot_partition_sha256': digest(Path('/dev/disk/by-partlabel/BOOT')),
        'hardware_kit_sha256': digest(KIT),
        'failed_service_count': failed_services(),
        'observed': observed,
    }
    report['accepted'] = accepted(report)
    print(json.dumps(report, indent=2))
    return int(args.require_accepted and not report['accepted'])


if __name__ == '__main__':
    raise SystemExit(main())
