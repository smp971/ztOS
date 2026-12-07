"""Suspend sequence semantics and refusal of unreviewed Crown inputs."""
import importlib.util
import importlib.machinery
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).parents[3]
spec = importlib.util.spec_from_file_location('prepare_crown_sleep', ROOT/'scripts/prepare-crownlte-sleep.py')
prepare = importlib.util.module_from_spec(spec)
spec.loader.exec_module(prepare)


class PreparationTests(unittest.TestCase):
    def test_failed_sysfs_action_is_submitted_once_and_fd_is_closed(self):
        loader = importlib.machinery.SourceFileLoader('crown_sleep_trial', str(ROOT/'devices/samsung-crownlte/tools/crown-sleep-trial'))
        spec = importlib.util.spec_from_loader(loader.name, loader)
        trial = importlib.util.module_from_spec(spec);loader.exec_module(trial)
        with mock.patch.object(trial.os,'O_CLOEXEC',0,create=True), mock.patch.object(trial.os,'open',return_value=9), mock.patch.object(trial.os,'close') as close, mock.patch.object(trial.os,'write',side_effect=OSError(16,'busy')) as write:
            with self.assertRaises(OSError): trial.write('/sys/power/state','mem')
            write.assert_called_once_with(9,b'mem')
            close.assert_called_once_with(9)

    def test_modified_shared_input_is_refused_before_output_is_created(self):
        expected = json.loads((prepare.BOARD/'source-sha256.json').read_text())
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for rel in expected:
                target = root/rel;target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ROOT/rel,target)
            (root/'power/suspend/platform.c').write_text('unreviewed replacement')
            with mock.patch.object(prepare, 'ROOT', root):
                with self.assertRaisesRegex(ValueError, 'Shared sleep input changed'):
                    prepare.prepare(root/'output')
            self.assertFalse((root/'output').exists())

    def test_full_mif_trial_is_not_an_exposed_cli_mode(self):
        tool = ROOT/'devices/samsung-crownlte/tools/crown-sleep-trial'
        result = subprocess.run([sys.executable,str(tool),'--phase','full-mif',
                                 '--result','unused','--validate-only'],capture_output=True)
        self.assertEqual(result.returncode, 2)

    @unittest.skipUnless(shutil.which('cc'), 'requires a C compiler')
    def test_real_sequence_engine_masking_conditions_timeouts_and_save_validity(self):
        source = ROOT/'power/suspend'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory)/'sequence-test'
            subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Wno-unused-parameter','-Werror',
                            str(source/'sequence.c'),str(source/'test-sequence.c'),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)


if __name__ == '__main__':
    unittest.main()
