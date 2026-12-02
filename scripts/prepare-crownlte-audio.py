#!/usr/bin/env python3
"""Adapt the maintained ABOX source to the physically verified Crown amplifiers."""
import argparse
import importlib.util
from pathlib import Path

REMAP = '''/* MAX98512 revision B translation from Samsung's GPL max98512_remap_reg,
 * LineageOS/android_kernel_samsung_universal9810,
 * 5a2dd7d6f3a05168d2f1303c3b29e9e9fa39b781, max98512_remap_reg().
 * Copyright (C) 2017 Maxim Integrated Products, GPL-2.0-or-later. */
static bool crown_amp_rev_b[2];
static u16 crown_amp_reg(u8 addr, u16 reg)
{
    if (!crown_amp_rev_b[addr == AMP_R]) return reg;
    if (reg >= 0x0020 && reg <= 0x0028) return reg + 3;
    if (reg >= 0x002b && reg <= 0x004c) return reg + 1;
    if (reg >= 0x004f && reg <= 0x0053) return reg + 2;
    if (reg >= 0x0058 && reg <= 0x005f) return reg - 2;
    if (reg >= 0x0070 && reg <= 0x007f) return reg - 18;
    if (reg >= 0x0080 && reg <= 0x008d) return reg - 13;
    if (reg == 0x0400) return 0x0500;
    if (reg == 0x0401) return 0x0501;
    if (reg == 0x0402) return 0x0600;
    return reg;
}

'''

DETECT = '''    if (!amp_bus) { ret = -ENODEV; goto err; }
    for (i = 0; i < 2; i++) {
        int addr = i ? AMP_R : AMP_L;
        int revision = amp_read(addr, 0x0402);
        if (revision < 0x40 || revision > 0x4f) {
            revision = amp_read(addr, 0x0600);
            if (revision < 0x40 || revision > 0x4f) {
                pr_err("snd-crown-abox: unknown amplifier revision at %02x\\n", addr);
                ret = -ENODEV; goto err;
            }
            crown_amp_rev_b[i] = true;
        }
        pr_info("snd-crown-abox: amplifier %02x revision %02x, map %s\\n",
                addr, revision, crown_amp_rev_b[i] ? "B" : "A");
    }
'''


def prepare(source):
    def replace(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise ValueError('ABOX source changed; inspect anchor: ' + old[:75])
        source = source.replace(old, new, 1)
    if 'crown_amp_rev_b' in source:
        raise ValueError('Source is already Crown-adapted')
    replace('static void amp_write(u8 addr, u16 reg, u8 val)', REMAP + 'static void amp_write(u8 addr, u16 reg, u8 val)')
    replace('u8 buf[3] = { reg >> 8, reg & 0xff, val };',
            'u16 mapped = crown_amp_reg(addr, reg);\n\tu8 buf[3] = { mapped >> 8, mapped & 0xff, val };')
    replace('u8 address[2] = { reg >> 8, reg & 0xff }, value;',
            'u16 mapped = crown_amp_reg(addr, reg);\n\tu8 address[2] = { mapped >> 8, mapped & 0xff }, value;')
    replace('static struct i2c_gpio_platform_data amp_i2c = { .udelay = 5 };',
            'static struct i2c_gpio_platform_data amp_i2c = { .udelay = 25 };')
    replace('\tINIT_DELAYED_WORK(&gear_work, gear_tell);',
            '\tif (!of_machine_is_compatible("samsung,crownlte"))\n\t\treturn -ENODEV;\n\n\tINIT_DELAYED_WORK(&gear_work, gear_tell);')
    replace('\tret = snd_card_new(dev, SNDRV_DEFAULT_IDX1, "ZrnAbox", THIS_MODULE, 0, &card);',
            DETECT + '\n\tret = snd_card_new(dev, SNDRV_DEFAULT_IDX1, "ZrnAbox", THIS_MODULE, 0, &card);')
    replace('"Galaxy S9 speakers"', '"Galaxy Note9 speakers"')
    replace('"Galaxy S9 speakers (ABOX %c%c%c%c, MAX98512)"', '"Galaxy Note9 speakers (ABOX %c%c%c%c, MAX98512)"')
    return source


def validate_stock_dtb(path):
    root = Path(__file__).resolve().parents[1]
    spec = importlib.util.spec_from_file_location('crown_audio_verify', root / 'scripts/verify-crownlte.py')
    v = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(v)
    tree = v.fdt(path.read_bytes())
    v.require(b'Crown' in tree['/'].get('model', b''), 'not a Crown stock DTB')
    def check(node, prop, expected):
        v.require(v.cells(tree[node][prop]) == expected, f'unexpected {node}:{prop}')
    check('/abox@398786560', 'reg', [0, 0x17c50000, 0x10000, 0, 0x17c10000, 0x10000, 0, 0x17d00000, 0x31000])
    check('/abox_gic@399441920', 'reg', [0, 0x17cf1000, 0x1000, 0, 0x17cf2000, 0x1004])
    check('/abox_gic@399441920', 'interrupts', [0, 76, 0])
    amp = '/hsi2c@108C0000/max98512@39'
    for prop, value in [('reg', [0x39]), ('maxim,sub_reg', [0x3a]),
                        ('maxim,spk-gain', [5]), ('maxim,spk-gain-rcv', [1]),
                        ('maxim,digital-gain-rcv', [0x34]), ('maxim,mono_stereo', [1])]:
        check(amp, prop, value)
    phandles = {v.cells(data['phandle'])[0]: node for node, data in tree.items() if 'phandle' in data}
    codec = '/spi@10470000/cs47l93@0'
    reset = v.cells(tree[codec]['reset-gpios'])
    v.require(phandles[reset[0]] == '/pinctrl@10430000/gpg1' and reset[1:] == [0, 0], 'codec reset differs')
    for prop, rail, voltage in [('AVDD-supply', 'LDO33', 1800000), ('DCVDD-supply', 'LDO34', 1200000)]:
        node = phandles[v.cells(tree[codec][prop])[0]]
        v.require(node.endswith('/' + rail), 'codec supply differs')
        check(node, 'regulator-min-microvolt', [voltage])
        check(node, 'regulator-max-microvolt', [voltage])
    for prop, pin in [('gpio_scl', 4), ('gpio_sda', 5)]:
        cells = v.cells(tree['/hsi2c@108C0000'][prop])
        v.require(phandles[cells[0]] == '/pinctrl@10830000/gpp4' and cells[1] == pin, 'amplifier GPIO mismatch')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stock-dtb', type=Path, required=True)
    parser.add_argument('--source', type=Path, default=Path(__file__).parents[1] / 'audio/driver/snd-zrn-abox.c')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    validate_stock_dtb(args.stock_dtb)
    if args.output.exists():
        parser.error('output already exists')
    result = prepare(args.source.read_text(encoding='utf-8'))
    args.output.mkdir(parents=True)
    (args.output / 'snd-crown-abox.c').write_bytes(result.encode())
    (args.output / 'Kbuild').write_bytes(b'obj-m += snd-crown-abox.o\n')
    print('Crown ABOX source prepared with maintained voice/microphone paths')
