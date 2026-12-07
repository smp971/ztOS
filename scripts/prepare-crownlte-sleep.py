#!/usr/bin/env python3
"""Prepare Crown-only diagnostic/AP-suspend modules from reviewed shared code."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

ROOT = Path(__file__).parents[1]
BOARD = ROOT/'devices/samsung-crownlte/modules/sleep'


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError('Sleep source anchor changed: ' + old[:75])
    return text.replace(old, new)


def prepare(output):
    expected = json.loads((BOARD/'source-sha256.json').read_text())
    for rel, digest in expected.items():
        if hashlib.sha256((ROOT/rel).read_bytes()).hexdigest() != digest:
            raise ValueError('Shared sleep input changed; review before preparing: ' + rel)
    if output.exists():
        raise ValueError('Output already exists')
    output.mkdir(parents=True)
    source = ROOT/'power/suspend'
    text = (source/'platform.c').read_text()
    text = replace_once(text, 'of_machine_is_compatible("samsung,exynos9810")',
                        'of_machine_is_compatible("samsung,crownlte")')
    text = replace_once(text, 'static bool mif_sleep;', 'static bool mif_sleep;\nstatic bool crown_initialized;')
    text = replace_once(text, 'module_param_cb(mif_sleep, &dry_run_ops, &mif_sleep, 0600);',
                        'module_param(mif_sleep, bool, 0400); /* Full MIF entry is not accepted on Crown. */')
    # ALIVE starts with ETC1 at +0; GPA0..3 CON/DAT start at +0x20.
    # EINT mask/pending/filter registers use their separate indexed offsets.
    anchor = 'mapped_base(0x14050000) + i * 0x20'
    if text.count(anchor) != 2:
        raise ValueError('ALIVE quiet/save source changed')
    text = text.replace(anchor, 'mapped_base(0x14050000) + 0x20 + i * 0x20')
    text = replace_once(text, 'mapped_base(0x14050000) + (b / 8) * 0x20 + 4',
                        'mapped_base(0x14050000) + 0x20 + (b / 8) * 0x20 + 4')
    text = text.replace('0x14050004 + N x 0x20', '0x14050024 + N x 0x20')
    text = text.replace('CON of gpaN is at 0x14050000 + N x 0x20', 'CON of gpaN is at 0x14050020 + N x 0x20')
    # Crown uses the Exynos9810 SICD wake masks confirmed by zrn-sicd and
    # Samsung's power audit. The broader S9 trial masks latch GRP4 on Note9.
    text = replace_once(
        text,
        'i == 0 ? ((usbl2 ? 0xd00d7e7e : 0xd00f7e7e) & ~BIT(1)) :\n\t\t\t       (i == 3 ? 0 : 0xffff00ff)',
        'i == 0 ? (0x400001e0 & ~BIT(1)) : 0')
    text = replace_once(text, 'if (probe_save && enable_deep)', 'if (mif_sleep) return -EPERM;\n\tif (probe_save && enable_deep)')
    text = replace_once(text, 'static int begin_platform(void)\n{',
                        'static int begin_platform(void)\n{\n\tif (dry_run) return 0;\n\tif (!crown_initialized) return -EPERM;')
    start = '\t\thold_mif();\n\t\tret = initialize_sleep_defaults();\n\t\tif (ret)\n\t\t\tgoto fail;\n\t\tif (pdn)\n\t\t\tapply_pdn();'
    text = replace_once(text, start, '\t\t/* Crown registration is read-only. Initialization is a separate explicit step. */')
    marker = 'static int __init system_sleep_init(void)'
    activation = '''static int crown_initialize(const char *value, const struct kernel_param *unused)
{
 bool requested;
 unsigned int flags;
 u32 old_gate;
 int ret = kstrtobool(value, &requested);
 if (ret || !requested) return -EINVAL;
 if (!mapped_base(0x02040000)) return -ENODEV;
 flags = lock_system_sleep();
 if (!dry_run || prepared || !enable_deep) { ret = -EBUSY; goto out; }
 if (crown_initialized) { ret = 0; goto out; }
 old_gate = readl_relaxed(mapped_base(0x02040000) + 0xf95c);
 if (old_gate > 1) { ret = -EINVAL; goto out; }
 hold_mif();
 ret = initialize_sleep_defaults();
 if (!ret) {
  if (pdn) apply_pdn();
  crown_initialized = true;
 } else {
  writel_relaxed(old_gate, mapped_base(0x02040000) + 0xf95c);
  dsb(sy);
 }
out:
 unlock_system_sleep(flags);
 return ret;
}
static const struct kernel_param_ops crown_init_ops = { .set = crown_initialize, .get = param_get_bool };
module_param_cb(initialize, &crown_init_ops, &crown_initialized, 0600);

'''
    text = replace_once(text, marker, activation+marker)
    (output/'platform.c').write_text(text)
    for name in ('sequence.c', 'sequence.h', 'sleep-tables.h', 'init-memory.h', 'wdt-resume.h'):
        shutil.copyfile(source/name, output/name)
    text = (ROOT/'power/hotplug/zrn_hotplug_main.c').read_text()
    text = replace_once(text, '!of_machine_is_compatible("samsung,starlte") && !of_machine_is_compatible("samsung,exynos9810")',
                        '!of_machine_is_compatible("samsung,crownlte")')
    (output/'hotplug.c').write_text(text)
    shutil.copyfile(BOARD/'crown-sleep-audit.c', output/'crown-sleep-audit.c')
    (output/'Makefile').write_text('obj-m += crown-system-sleep.o crown-hotplug.o crown-sleep-audit.o\ncrown-system-sleep-y := platform.o sequence.o\ncrown-hotplug-y := hotplug.o\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    prepare(args.output.resolve())
    print('CROWN_SLEEP_SOURCES_PREPARED_NO_HARDWARE_ACCESS')
