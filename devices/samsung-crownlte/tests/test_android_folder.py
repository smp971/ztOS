"""Android folder follows launcher changes and never executes desktop Exec."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

SOURCE = Path(__file__).parents[3] / 'apps/android-folder/catalogue.py'
spec = importlib.util.spec_from_file_location('android_folder_catalogue', SOURCE)
catalogue = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalogue)


class AndroidFolder(unittest.TestCase):
    def test_system_shortcuts_are_visible_and_desktop_actions_do_not_replace_names(self):
        with tempfile.TemporaryDirectory() as root:
            p = Path(root) / 'waydroid.com.android.settings.desktop'
            p.write_text('[Desktop Entry]\nType=Application\nName=Settings\nNoDisplay=true\n'
                         'Exec=untrusted-command\nIcon=settings.png\n'
                         '[Desktop Action app_settings]\nName=App Settings\nIcon=other.png\n', encoding='utf-8')
            self.assertEqual(catalogue.applications(root), [('com.android.settings', 'Setări Android', 'settings.png')])

    def test_catalogue_tracks_install_and_uninstall(self):
        with tempfile.TemporaryDirectory() as root:
            p = Path(root) / 'waydroid.org.example.music.desktop'
            self.assertEqual(catalogue.applications(root), [])
            p.write_text('[Desktop Entry]\nType=Application\nName=Music 100%\n', encoding='utf-8')
            self.assertEqual(catalogue.applications(root), [('org.example.music', 'Music 100%', '')])
            p.unlink()
            self.assertEqual(catalogue.applications(root), [])

    def test_invalid_packages_hidden_and_broken_entries_are_skipped(self):
        with tempfile.TemporaryDirectory() as root:
            for package, text in (
                ('org.example.bad;command', '[Desktop Entry]\nType=Application\n'),
                ('org.example.hidden', '[Desktop Entry]\nType=Application\nHidden=true\n'),
                ('org.example.broken', 'broken file'),
            ):
                (Path(root) / f'waydroid.{package}.desktop').write_text(text, encoding='utf-8')
            self.assertEqual(catalogue.applications(root), [])


if __name__ == '__main__':
    unittest.main()
