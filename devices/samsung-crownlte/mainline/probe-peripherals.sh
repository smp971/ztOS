#!/bin/busybox sh
# SPDX-License-Identifier: GPL-2.0-only
export PATH=/bin
/bin/busybox --install -s /bin
mkdir -p /proc /sys /run
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev

report() {
    printf '<5>CROWN_PERIPHERALS %s\n' "$*" >/dev/kmsg
    printf '\n%s\n' "$*" >/dev/tty0
    printf '%s\r\n' "$*" >>/run/peripheral-status
}

protect_ufs() {
    for disk in /sys/block/sd*; do
        case "$(readlink -f "$disk/device")" in */11120000.ufs/*) ;; *) continue ;; esac
        name=${disk##*/}
        blockdev --setro "/dev/$name" || return 1
        for part in "$disk/$name"[0-9]*; do
            [ -f "$part/partition" ] || continue
            blockdev --setro "/dev/${part##*/}" || return 1
        done
    done
}

probe_ufs() {
    modprobe crown_ufs || return 1
    for delay in 1 2 3 4 5 6 7 8; do
        [ -z "$watchdog" ] || printf . >&9
        [ -b /dev/sda ] && [ -b /dev/sda25 ] && break
        sleep 1
    done
    [ -b /dev/sda ] && [ -b /dev/sda25 ] || return 1
    case "$(readlink -f /sys/block/sda/device)" in */11120000.ufs/*) ;; *) return 1 ;; esac
    protect_ufs || return 1
    grep -qx PARTNAME=USERDATA /sys/class/block/sda25/uevent || return 1
    [ "$(blockdev --getro /dev/sda)" = 1 ] && [ "$(blockdev --getro /dev/sda25)" = 1 ] || return 1
    size=$(blockdev --getss /dev/sda) || return 1
    [ "$(dd if=/dev/sda bs="$size" skip=1 count=1 2>/dev/null | head -c 8)" = 'EFI PART' ] || return 1
    magic=$(dd if=/dev/sda25 bs=512 skip=2 count=1 2>/dev/null | head -c 4 | od -An -tx1 | tr -d ' \n')
    [ "$magic" = 1020f5f2 ] || return 1
    report "UFS ready: $(blockdev --getsize64 /dev/sda) bytes, GPT and USERDATA F2FS read, read-only"
}

probe_usb() {
    modprobe s9p_max77705_muic || return 1
    modprobe phy_exynos9810_usbdrd || return 1
    modprobe dwc3 || return 1
    modprobe libcomposite || return 1
    modprobe usb_f_acm || return 1
    for delay in 1 2 3 4 5; do
        set -- /sys/class/udc/*
        [ -e "$1/state" ] && break
        sleep 1
    done
    [ -e "$1/state" ] || return 1
    udc=${1##*/}
    mount -t configfs configfs /sys/kernel/config || return 1
    gadget=/sys/kernel/config/usb_gadget/crown-mainline
    mkdir -p "$gadget" || return 1
    echo 0x1d6b >"$gadget/idVendor" && echo 0x0104 >"$gadget/idProduct" || return 1
    mkdir -p "$gadget/strings/0x409" "$gadget/configs/c.1" "$gadget/functions/acm.GS0" || return 1
    echo 'Galaxy Note9 mainline probe' >"$gadget/strings/0x409/product" || return 1
    echo crown-mainline >"$gadget/strings/0x409/serialnumber" || return 1
    ln -s "$gadget/functions/acm.GS0" "$gadget/configs/c.1/acm.GS0" || return 1
    echo "$udc" >"$gadget/UDC" || return 1
    report "USB ACM bound: $udc"
}

probe_touch() {
    report 'Loading Y771 touch driver'
    modprobe s6sy761 || return 1
    report 'Y771 touch driver loaded'
    touch_client=
    for client in /sys/bus/i2c/devices/*-0048; do
        [ -d "$client" ] || continue
        case "$(readlink -f "$client")" in
            */104b0000.i2c/*) touch_client=${client##*/}; break ;;
        esac
    done
    if [ -z "$touch_client" ]; then
        report 'Y771 I2C client missing on 104b0000.i2c'
        return 1
    fi
    report "Y771 I2C client: $touch_client"
    ticks=0
    while [ "$ticks" -lt 36 ]; do
        [ -z "$watchdog" ] || printf . >&9
        for node in /sys/class/input/event*; do
            [ -r "$node/device/name" ] || continue
            [ "$(cat "$node/device/name")" = s6sy761 ] || continue
            report 'Touch ready: tap or swipe within 15 seconds'
            if timeout -k 1 15 dd if="/dev/${node##*/}" of=/dev/null bs=24 count=2 2>/dev/null; then
                report 'Touch events received'
            else
                report 'Touch input registered, no events received'
            fi
            return 0
        done
        if [ "$ticks" = 0 ]; then
            report 'Requesting touch power recovery'
            modprobe s9p_acpm || report 'Touch power recovery unavailable'
            report 'Waiting for touch input device'
        fi
        sleep 1
        ticks=$((ticks + 1))
    done
    return 1
}

report "Linux $(uname -r) on Galaxy Note9"
watchdog=
if [ -c /dev/watchdog0 ]; then
    exec 9>/dev/watchdog0
    watchdog=1
    printf . >&9
fi

report 'Checking UFS'
probe_ufs || report 'UFS probe failed'
dmesg -n 7
report 'Checking I2C and USB'
if modprobe s9p_clkgate && modprobe i2c_exynos5; then
    probe_usb || report 'USB probe failed'
    if [ -n "$udc" ]; then
        for delay in 1 2 3 4 5; do
            [ "$(cat "/sys/class/udc/$udc/state")" = configured ] && break
            sleep 1
        done
        report "USB host state: $(cat "/sys/class/udc/$udc/state")"
        # A host that does not read ACM must not hold up the hardware probe.
        if [ -c /dev/ttyGS0 ]; then
            tail -n +1 -f /run/peripheral-status 9>&- 2>/dev/null >/dev/ttyGS0 &
        fi
    fi
    report 'Checking touch'
    probe_touch || report 'Touch probe failed'
else
    report 'Clock or I2C setup failed'
fi
report 'Returning to ztOS'
sleep 5
if [ "$watchdog" ]; then
    printf V >&9
    exec 9>&-
fi
reboot -f
while :; do sleep 60; done
