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


if __name__ == '__main__':
    unittest.main()
