#!/usr/bin/env bash
# Work on an unmounted copy; preserve vendor.img.stock for rollback.
set -euo pipefail
[[ $EUID == 0 ]] || exit 1
here=$(cd -- "$(dirname -- "$0")" && pwd)
images=/usr/share/waydroid-extra/images
[[ $(lxc-info -P /var/lib/waydroid/lxc -n waydroid -sH 2>/dev/null || true) == STOPPED ]] || {
    echo 'Stop the Waydroid session and container service first.' >&2; exit 1;
}
python3 - <<'PYCONFIG'
import configparser
from pathlib import Path
import tomllib
config = configparser.ConfigParser()
config.read('/var/lib/waydroid/waydroid.cfg')
geometry = (config.get('properties', 'persist.waydroid.width', fallback=''),
            config.get('properties', 'persist.waydroid.height', fallback=''))
allowed = {('360', '672')}
manifest = Path('/vendor/ztos/manifest.toml')
if manifest.is_file() and tomllib.loads(manifest.read_text()).get('device', {}).get('codename') == 'samsung-crownlte':
    # Accepted Note9 compact portrait app area, with the host at scale 3.5.
    # The guarded binary patch disables hotplug, independently of dimensions.
    allowed.add(('411', '777'))
if geometry not in allowed:
    raise SystemExit('Composer hotplug fix requires an accepted fixed logical geometry.')
PYCONFIG
cp -an --reflink=auto --sparse=always "$images/vendor.img" "$images/vendor.img.stock"
work=$(mktemp -d "$images/.vendor.XXXXXX")
cleanup() {
    if mountpoint -q "$work/root"; then umount "$work/root" || return; fi
    rm -rf -- "$work"
}
trap cleanup EXIT
cp --reflink=auto --sparse=always --preserve=all "$images/vendor.img.stock" "$work/vendor.img"
mkdir "$work/root"
mount -o loop,rw "$work/vendor.img" "$work/root"
python3 "$here/patch-composer.py" "$work/root/lib64/hw/hwcomposer.waydroid.so"
umount "$work/root"
rc=0
e2fsck -fy "$work/vendor.img" || rc=$?
(( rc <= 1 ))
mv -T "$work/vendor.img" "$images/vendor.img"
