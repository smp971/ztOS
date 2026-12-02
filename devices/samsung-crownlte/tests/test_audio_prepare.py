"""Crown adaptation must preserve voice paths and keep revision-B register writes correct."""
import importlib.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).parents[3]
spec = importlib.util.spec_from_file_location('prepare_crown_audio', ROOT / 'scripts/prepare-crownlte-audio.py')
audio = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audio)


class CrownAudioPreparation(unittest.TestCase):
    def test_upstream_voice_paths_survive_crown_adaptation(self):
        source = (ROOT / 'audio/driver/snd-zrn-abox.c').read_text(encoding='utf-8')
        prepared = audio.prepare(source)
        for feature in ('mmu_map(IOVA_VPARAM, CP_VPARAM_PA, CP_VPARAM_SIZE)',
                        'static int call_mic(bool on)', 'module_param_cb(call_diag,',
                        'crown_voice_prepare();', 'module_param_cb(crown_voice_start,',
                        'crown_amp_reg(addr, reg)', 'of_machine_is_compatible("samsung,crownlte")'):
            self.assertIn(feature, prepared)
        call = prepared.split('static int call_set(int route)', 1)[1].split('static __maybe_unused void sfr_field', 1)[0]
        self.assertNotIn('writel(0, magic)', call)
        self.assertIn('Copyright (C) 2017 Maxim Integrated Products', prepared)
        with self.assertRaisesRegex(ValueError, 'already Crown'):
            audio.prepare(prepared)

    def test_changed_writer_is_rejected_before_hardware_source_is_emitted(self):
        source = (ROOT / 'audio/driver/snd-zrn-abox.c').read_text(encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'source changed'):
            audio.prepare(source.replace('u8 buf[3] = { reg >> 8, reg & 0xff, val };', 'changed_writer();'))

    @unittest.skipUnless(shutil.which('cc'), 'requires a C compiler')
    def test_revision_b_translation_boundaries_and_amp_selection(self):
        code = '#include <stdbool.h>\n#include <stdint.h>\n#include <assert.h>\ntypedef uint8_t u8;typedef uint16_t u16;\n#define AMP_R 0x3a\n'
        code += audio.REMAP + '''
int main(void) {
 assert(crown_amp_reg(0x39, 0x0400)==0x0400);
 crown_amp_rev_b[0]=true;
 assert(crown_amp_reg(0x39,0x0400)==0x0500);
 assert(crown_amp_reg(0x39,0x0401)==0x0501);
 assert(crown_amp_reg(0x39,0x0402)==0x0600);
 assert(crown_amp_reg(0x3a,0x0400)==0x0400);
 const u16 pairs[][2]={{0x1f,0x1f},{0x20,0x23},{0x28,0x2b},{0x29,0x29},
 {0x2b,0x2c},{0x4c,0x4d},{0x4f,0x51},{0x53,0x55},{0x58,0x56},
 {0x5f,0x5d},{0x70,0x5e},{0x7f,0x6d},{0x80,0x73},{0x8d,0x80},{0x8e,0x8e}};
 for(unsigned i=0;i<sizeof(pairs)/sizeof(pairs[0]);i++)assert(crown_amp_reg(0x39,pairs[i][0])==pairs[i][1]);
 crown_amp_rev_b[1]=true;assert(crown_amp_reg(0x3a,0x0400)==0x0500);
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'map.c').write_text(code, encoding='utf-8')
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', str(root/'map.c'), '-o', str(root/'map')], check=True)
            subprocess.run([str(root/'map')], check=True)


if __name__ == '__main__':
    unittest.main()
