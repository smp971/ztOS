"""Reject foreign or damaged RTC modules before hardware access."""
import hashlib
import importlib.machinery
import importlib.util
from pathlib import Path
import unittest

path = Path(__file__).parents[1] / 'tools/crown-rtc'
loader = importlib.machinery.SourceFileLoader('crown_rtc', str(path))
spec = importlib.util.spec_from_loader(loader.name, loader)
rtc = importlib.util.module_from_spec(spec)
loader.exec_module(rtc)


class RtcIdentity(unittest.TestCase):
    def test_only_exact_arm64_module_and_configuration_are_accepted(self):
        config = 'CONFIG_RTC_CLASS=y\nCONFIG_COMPAT=y\n'
        data = b'\x7fELF' + b'\0' * 14 + b'\xb7\0'
        build = {'release': '7.1-crown',
                 'config_sha256': hashlib.sha256(''.join(sorted(config.splitlines(True))).encode()).hexdigest(),
                 'module_sha256': hashlib.sha256(data).hexdigest()}
        # The canonical ordering is independent of .config line order.
        rtc.verify(config, '7.1-crown', build, data)
        for cfg, release, payload in ((config, '7.1-s9', data),
                                      (config.replace('=y', '=m'), '7.1-crown', data),
                                      (config, '7.1-crown', data + b'changed')):
            with self.assertRaises(ValueError):
                rtc.verify(cfg, release, build, payload)
        foreign = data[:18] + b'\x3e\0'
        build['module_sha256'] = hashlib.sha256(foreign).hexdigest()
        with self.assertRaisesRegex(ValueError, 'payload'):
            rtc.verify(config, '7.1-crown', build, foreign)
