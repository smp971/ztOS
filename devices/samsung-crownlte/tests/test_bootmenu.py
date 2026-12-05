"""Exercise the actual freestanding Android decompressor without device I/O."""
import ctypes
import gzip
import importlib.util
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

MENU = Path(__file__).parents[1] / 'bootmenu'
spec = importlib.util.spec_from_file_location('crown_bootmenu_prepare', MENU / 'prepare.py')
prepare = importlib.util.module_from_spec(spec)
spec.loader.exec_module(prepare)


class ImageParserTests(unittest.TestCase):
    def test_truncated_sections_and_wrong_headers_are_rejected(self):
        header = bytearray(2048)
        header[:8] = b'ANDROID!'
        struct.pack_into('<I', header, 36, 2048)
        struct.pack_into('<I', header, 8, 64)
        self.assertEqual(prepare.parts(bytes(header) + bytes(64))['kernel'], bytes(64))
        for data in [b'', bytes(2048), bytes(header), bytes(header) + bytes(63)]:
            with self.assertRaises(ValueError):
                prepare.parts(data)


@unittest.skipUnless(shutil.which('cc'), 'requires a C compiler')
class InflateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        out = Path(cls.temp.name) / 'inflate.so'
        subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-fPIC', '-shared',
                        '-I', str(MENU), str(MENU / 'inflate.c'), str(MENU / 'puff.c'),
                        '-o', str(out)], check=True)
        cls.dll = ctypes.CDLL(str(out))
        cls.inflate = cls.dll.crown_inflate
        cls.inflate.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_void_p, ctypes.c_ulong]
        cls.inflate.restype = ctypes.c_int

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_inflate(self, data, size):
        output = ctypes.create_string_buffer(size + 32)
        ctypes.memset(output, 0x5a, size + 32)
        result = self.inflate(ctypes.byref(output, 16), size, data, len(data))
        self.assertEqual(output.raw[:16], b'Z' * 16)
        self.assertEqual(output.raw[-16:], b'Z' * 16)
        return result, output.raw[16:-16]

    def test_fixed_dynamic_stored_and_overlapping_deflate(self):
        for level in [0, 1, 6, 9]:
            for data in [b'a', b'abcd' * 20000, bytes(range(256)) * 300]:
                with self.subTest(level=level, size=len(data)):
                    result, output = self.run_inflate(gzip.compress(data, compresslevel=level, mtime=0), len(data))
                    self.assertEqual(result, 0)
                    self.assertEqual(output, data)

    def test_corruption_truncation_header_and_output_bounds(self):
        raw = bytes((i * 197 + i // 17) % 256 for i in range(100000))
        packed = gzip.compress(raw, mtime=0)
        for offset in [0, 2, 3, 4, -8, -4]:
            bad = bytearray(packed)
            bad[offset] ^= 1
            self.assertNotEqual(self.run_inflate(bytes(bad), len(raw))[0], 0)
        for size in [0, 12, 19, len(packed) - 9]:
            self.assertNotEqual(self.run_inflate(packed[:size], len(raw))[0], 0)
        self.assertNotEqual(self.run_inflate(packed, len(raw) - 1)[0], 0)
        self.assertNotEqual(self.run_inflate(packed, len(raw) + 1)[0], 0)
        # A complete gzip envelope containing a truncated raw deflate stream
        # reaches puff's freestanding longjmp error path.
        self.assertNotEqual(self.run_inflate(packed[:20] + packed[-8:], len(raw))[0], 0)


@unittest.skipUnless(shutil.which('cc'), 'requires a C compiler')
class DisplayTests(unittest.TestCase):
    def test_crown_gpio_keys_and_fixed_counter_match_the_board(self):
        code = '''#include <assert.h>
#include "crown-board.h"
int main(void) {
 assert(CROWN_GPA0_DAT==0x14050024UL);
 assert(CROWN_GPA2_DAT==0x14050064UL);
 assert(CROWN_COUNTER_HZ==26000000UL);
 assert(crown_keys_decode(0xffffffff,0xffffffff)==0);
 assert(crown_keys_decode(0xfffffff7,0xffffffff)==1);
 assert(crown_keys_decode(0xffffffef,0xffffffff)==2);
 assert(crown_keys_decode(0xffffffff,0xffffffef)==4);
 assert(crown_keys_decode(0xffffffe7,0xffffffef)==7);
 assert(crown_keys_decode(0xffffffdf,0xffffffff)==0);
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'test.c').write_text(code)
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', str(MENU),
                            str(root / 'test.c'), '-o', str(root / 'test')], check=True)
            subprocess.run([str(root / 'test')], check=True)

    def test_shadow_requests_select_enabled_windows_and_preserve_trigger_bits(self):
        code = '''#include <assert.h>
#include "crown-display.h"
int main(void) {
 assert(crown_decon_update_request(0)==0);
 assert(crown_decon_update_request(0x1)==0x80000001U);
 assert(crown_decon_update_request(0x00010010)==0x80000012U);
 assert(crown_decon_update_request(0x00111111)==0x8000003fU);
 assert(crown_decon_update_request(0x00eeeeee)==0);
 assert(crown_decon_update_request(0xff000000)==0);
 assert(crown_decon_unmask(0x1281)==0x1281);
 assert(crown_decon_unmask(0x1291)==0x1281);
 const uint32_t values[]={0,0xffffffff,0xdeadbeef,0x98765432};
 for(unsigned int i=0;i<sizeof(values)/sizeof(values[0]);i++) {
  uint32_t v=values[i],u=crown_decon_unmask(v);
  assert((u & 1) && !(u & 16));
  assert(!((u^v) & ~17U));
 }
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'test.c').write_text(code)
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', str(MENU),
                            str(root / 'test.c'), '-o', str(root / 'test')], check=True)
            subprocess.run([str(root / 'test')], check=True)


if __name__ == '__main__':
    unittest.main()
