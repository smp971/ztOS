# SPDX-License-Identifier: GPL-2.0-only
import contextlib
import io
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import Mock, call, patch


TOOL = Path(__file__).resolve().parents[1] / 'tools' / 'crown-modem-check'


class ModemRecoveryTests(unittest.TestCase):
    def test_runtime_recovery_reuses_crown_boot_order_and_has_a_cooldown(self):
        tool = runpy.run_path(str(TOOL))
        recover = tool['recover']
        run = Mock()
        with tempfile.TemporaryDirectory() as work, contextlib.redirect_stdout(io.StringIO()):
            state = {'call': 'idle', 'data': '0', 'airplane': '0', 'sim': '?'}
            with patch.dict(recover.__globals__, RECOVERY_LOCK=Path(work) / 'lock',
                            command=run, status=lambda: state):
                self.assertTrue(recover(tool['recovery_allowed'], rate_limit=True))
                self.assertFalse(recover(tool['recovery_allowed'], rate_limit=True))
        self.assertEqual(run.call_args_list, [
            call('systemctl', 'stop', 'crown-network.service'),
            call('systemctl', 'restart', 'crown-modem-boot.service'),
            call('systemctl', 'start', 'crown-network.service'),
        ])

    def test_recovery_requires_an_idle_radio(self):
        allowed = runpy.run_path(str(TOOL))['recovery_allowed']
        idle = {'call': 'idle', 'data': '0', 'airplane': '0', 'sim': 'ready'}
        self.assertTrue(allowed(idle))
        self.assertFalse(allowed({}))
        for update in ({'call': 'active'}, {'data': '1'}, {'airplane': '1'},
                       {'sim': 'pin'}, {'sim': 'puk'}):
            with self.subTest(update=update):
                self.assertFalse(allowed(idle | update))
