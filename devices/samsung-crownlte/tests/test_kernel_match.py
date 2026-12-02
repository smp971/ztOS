"""Do not load a partial kit or one built against another kernel configuration."""
import hashlib
import importlib.machinery
import importlib.util
from pathlib import Path
import tempfile
import unittest

path = Path(__file__).parents[1] / 'tools/crown-kernel-match'
loader = importlib.machinery.SourceFileLoader('crown_kernel_match', str(path))
spec = importlib.util.spec_from_loader(loader.name, loader)
module = importlib.util.module_from_spec(spec)
loader.exec_module(module)
gate_loader = importlib.machinery.SourceFileLoader('crown_waydroid_ready', str(path.with_name('crown-waydroid-ready')))
gate_spec = importlib.util.spec_from_loader(gate_loader.name, gate_loader)
gate = importlib.util.module_from_spec(gate_spec)
gate_loader.exec_module(gate)


class KitIdentity(unittest.TestCase):
    def test_exact_configuration_and_payload_are_accepted(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            rel = 'usr/local/lib/crownlte/peripherals/crown-torch.ko'
            p = root / rel;p.parent.mkdir(parents=True);p.write_bytes(b'fixture module')
            cfg = 'CONFIG_ANDROID_BINDER_IPC=y\nCONFIG_COMPAT=y\n'
            meta = {'release': '7.1-test', 'config_sha256': module.config_hash(cfg),
                    'modules': {rel: hashlib.sha256(p.read_bytes()).hexdigest()}}
            module.verify(cfg, '7.1-test', meta, root)
            with self.assertRaisesRegex(ValueError, 'do not match'):
                module.verify(cfg.replace('CONFIG_COMPAT=y', '# CONFIG_COMPAT is not set'), '7.1-test', meta, root)
            with self.assertRaisesRegex(ValueError, 'do not match'):
                module.verify(cfg, 'other-release', meta, root)
            p.write_bytes(b'incomplete replacement')
            with self.assertRaisesRegex(ValueError, 'checksum'):
                module.verify(cfg, '7.1-test', meta, root)

    def test_module_paths_cannot_escape_the_kit(self):
        cfg = 'CONFIG_COMPAT=y\n'
        meta = {'release': 'test', 'config_sha256': module.config_hash(cfg),
                'modules': {'usr/local/lib/crownlte/../../../../etc/x.ko': '0' * 64}}
        with self.assertRaisesRegex(ValueError, 'path'):
            module.verify(cfg, 'test', meta)


class AndroidBootCondition(unittest.TestCase):
    def test_android_is_skipped_when_rolled_back_to_a_binderless_kernel(self):
        cfg = '\n'.join(('CONFIG_ANDROID_BINDER_IPC=y','CONFIG_ANDROID_BINDERFS=y',
                         'CONFIG_COMPAT=y','CONFIG_MEMFD_CREATE=y'))
        self.assertTrue(gate.ready(cfg, 'nodev\tbinder\n'))
        self.assertFalse(gate.ready(cfg.replace('CONFIG_COMPAT=y',''), 'nodev\tbinder\n'))
        self.assertFalse(gate.ready(cfg, 'nodev\toverlay\n'))


if __name__ == '__main__':
    unittest.main()
