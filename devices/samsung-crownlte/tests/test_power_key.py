"""Compile the actual compositor power-key/menu policy without hardware IO."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).parents[3]

@unittest.skipUnless(shutil.which('cc'), 'requires a C compiler')
class PowerKeyTests(unittest.TestCase):
    def test_short_hold_wake_cancel_and_deliberate_menu_release(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'power-key'
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror',
                            str(ROOT/'ztmetro/tests/power-key.c'),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

if __name__=='__main__': unittest.main()
