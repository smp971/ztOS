"""Read Waydroid's launcher catalogue without executing desktop-file commands."""
import configparser
import os
from pathlib import Path
import re

PACKAGE = re.compile(r'[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)+')


def applications(directory=None):
    if directory is None:
        directory = Path(os.environ.get('XDG_DATA_HOME', str(Path.home() / '.local/share'))) / 'applications'
    result = []
    for path in Path(directory).glob('waydroid.*.desktop'):
        package = path.name[len('waydroid.'):-len('.desktop')]
        if len(package) > 255 or not PACKAGE.fullmatch(package):
            continue
        config = configparser.ConfigParser(interpolation=None, strict=False)
        try:
            config.read_string(path.read_text(encoding='utf-8'))
            entry = config['Desktop Entry']
            if entry.get('Type') != 'Application' or entry.get('Hidden', '').lower() == 'true':
                continue
            # Waydroid marks system launchers NoDisplay to hide them from the
            # host's flat app list. They still belong inside this folder.
            name = ' '.join(entry.get('Name', package).split()) or package
            icon = entry.get('Icon', '').strip()
        except (OSError, UnicodeError, configparser.Error, KeyError):
            continue
        if package == 'com.android.settings':
            name = 'Setări Android'
        elif package == 'com.android.documentsui':
            name = 'Fișiere Android'
        result.append((package, name, icon))
    return sorted(result, key=lambda item: (item[1].casefold(), item[0]))
