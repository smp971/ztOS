"""Power workers obey current focus, including a focus change during thaw."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class PowerOrderingTests(unittest.TestCase):
    def trial(self, state, change='', marker=False):
        with tempfile.TemporaryDirectory(dir=ROOT / 'results') as directory:
            runtime = Path(directory)
            policy = runtime / 'ztos-waydroid-power-state'
            policy.write_text(state + '\n')
            commands = runtime / 'commands'
            commands.mkdir()
            sudo = commands / 'sudo'
            sudo.write_text('''#!/bin/bash
event=$3
if [[ $3 == display ]]; then event=$3:$4; fi
printf '%s\\n' "$event" >> "$XDG_RUNTIME_DIR/events"
if [[ $event == unfreeze && $CHANGE_POLICY == idle ]]; then
    printf 'idle\\n' > "$XDG_RUNTIME_DIR/ztos-waydroid-power-state"
elif [[ $event == display:off && $CHANGE_POLICY == active ]]; then
    printf 'active\\n' > "$XDG_RUNTIME_DIR/ztos-waydroid-power-state"
fi
''')
            sudo.chmod(0o755)
            launch = runtime / 'ztos-waydroid-launching'
            if marker:
                launch.write_text(str(os.getpid()))
            env = dict(os.environ, XDG_RUNTIME_DIR=str(runtime),
                       PATH=str(commands) + ':' + os.environ['PATH'],
                       CHANGE_POLICY=change)
            subprocess.run(['bash', str(ROOT / 'power.sh'), 'sync'], env=env, check=True, timeout=5)
            events = runtime / 'events'
            first = events.read_text().splitlines() if events.exists() else []
            if marker:
                launch.unlink()
                subprocess.run(['bash', str(ROOT / 'power.sh'), 'sync'], env=env, check=True, timeout=5)
            return first, events.read_text().splitlines() if events.exists() else []

    def test_stale_worker_uses_latest_idle_state(self):
        self.assertEqual(self.trial('idle')[0], ['display:off', 'freeze'])

    def test_home_during_thaw_finishes_frozen(self):
        self.assertEqual(self.trial('active', change='idle')[0], ['unfreeze', 'display:off', 'freeze'])

    def test_return_during_display_off_skips_stale_freeze(self):
        self.assertEqual(self.trial('screen-off', change='active')[0],
                         ['display:off', 'unfreeze', 'display:on'])

    def test_marker_cleanup_reconciles_deferred_idle(self):
        before, after = self.trial('idle', marker=True)
        self.assertEqual(before, [])
        self.assertEqual(after, ['display:off', 'freeze'])


if __name__ == '__main__':
    unittest.main()
