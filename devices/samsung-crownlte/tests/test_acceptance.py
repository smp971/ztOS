import runpy
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[3] / 'scripts/crownlte-acceptance.py'
CHECK = runpy.run_path(str(SCRIPT))


class CrownAcceptanceTest(unittest.TestCase):
    def test_build_identity_includes_workflow_attempt(self):
        build = dict.fromkeys(CHECK['BUILD_KEYS'], 'fixture')
        self.assertTrue(CHECK['build_matches'](build, build))
        self.assertFalse(CHECK['build_matches'](build, dict(build, workflow_attempt='2')))
        self.assertFalse(CHECK['build_matches']({}, {}))

    def test_acceptance_requires_a_new_boot_and_every_observation(self):
        observations = dict.fromkeys(CHECK['OBSERVATIONS'], 'pass')
        report = dict(build_matches=True, boot_changed=True, root_image_sha256='0' * 64,
                      boot_partition_sha256='1' * 64, hardware_kit_sha256='2' * 64,
                      failed_service_count=0, observed=observations)
        self.assertTrue(CHECK['accepted'](report))
        self.assertFalse(CHECK['accepted'](dict(report, boot_changed=False)))
        self.assertFalse(CHECK['accepted'](dict(report, hardware_kit_sha256=None)))
        for outcome in ('pending', 'fail'):
            self.assertFalse(CHECK['accepted'](dict(report, observed=dict(observations, suspend_resume=outcome))))

    def test_observations_cannot_silently_overwrite_a_failure(self):
        with self.assertRaises(ValueError):
            CHECK['parse_observations'](['touch=fail', 'touch=pass'])


if __name__ == '__main__':
    unittest.main()
