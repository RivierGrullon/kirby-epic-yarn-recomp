# SPDX-License-Identifier: GPL-3.0-only
"""Finder entry point for a game built locally by Kirby Setup."""
from contextlib import contextmanager
import os
from pathlib import Path
import plistlib
import re
import struct
import tempfile

from installer.setup_layout import _atomic, update_settings_data


BUNDLE_ID = 'dev.portinglab.kirby.play'
MINIMUM_MACOS = '13.0'


def app_icon(project):
    # The project's 512px PNG is the payload of a standard ic09 icon element.
    png = (project/'packaging/linux/yarn-mascot-icon.png').read_bytes()
    return struct.pack('>4sI4sI', b'icns', len(png)+16, b'ic09', len(png)+8) + png


ENTRY = b'''#!/bin/sh
set -eu
cd -- "${0%/*}/../../../.kirby"
{
    IFS= read -r user_revision
    IFS= read -r build_revision
} < play-selection
for revision in "$user_revision" "$build_revision"; do
    case "$revision" in ''|*[!0-9a-f]*) exit 1 ;; esac
    [ "${#revision}" -eq 12 ]
done
build="$PWD/$build_revision"
active=$(/usr/bin/plutil -extract current raw -o - "$build/local/user/installation.json")
case "$active" in ''|*[!0-9a-f]*) exit 1 ;; esac
[ "${#active}" -eq 64 ]
cd -- "$user_revision"
exec "$build/local/setup/installations/$active/WiiCompiled" --video --config "$PWD/local/user/settings.toml" "$@"
'''


def _user_revision(root, destination):
    marker = root.parent/'play-selection'
    if marker.is_symlink():
        raise ValueError('Invalid Mac save location')
    if marker.exists():
        with marker.open(encoding='ascii') as stream:
            revision = stream.readline().rstrip('\n')
    else:
        revision = root.name
        legacy = destination/'Play Kirby.command'
        if legacy.is_file() and not legacy.is_symlink():
            # Only recognize the exact shortcut emitted by older Setup releases.
            match = re.fullmatch(rb'#!/bin/sh\ncd -- "\$\{0%/\*\}" \|\| exit 1\n'
                                 rb'exec \./\.kirby/([a-f0-9]{12})/build/native/kirby-launcher "\$@"\n',
                                 legacy.read_bytes())
            if match:
                revision = match[1].decode('ascii')
    selected = root.parent/revision
    if not re.fullmatch('[a-f0-9]{12}', revision) or selected.is_symlink() or not selected.is_dir():
        raise ValueError('The Mac installation containing your saves is missing')
    return selected


@contextmanager
def _stage_app(app, project):
    if app.is_symlink():
        raise ValueError('Kirby.app must not be a link')
    if app.exists():
        info = app/'Contents/Info.plist'
        try:
            identity = plistlib.loads(info.read_bytes()).get('CFBundleIdentifier')
        except (OSError, plistlib.InvalidFileException, AttributeError):
            identity = None
        if identity != BUNDLE_ID:
            raise ValueError('A different Kirby.app already exists in the installation folder')
        binary = app/'Contents/MacOS/Kirby'
        for directory in (app/'Contents', binary.parent):
            if directory.is_symlink():
                raise ValueError('Kirby.app directories must not be links')
        if binary.is_symlink():
            raise ValueError('The Kirby.app executable must not be a link')
        if not binary.is_file() or binary.read_bytes() != ENTRY or not os.access(binary, os.X_OK):
            _atomic(binary, ENTRY, executable=True)
        yield
        return
    with tempfile.TemporaryDirectory(prefix='.kirby-app-', dir=app.parent) as temporary:
        staged = Path(temporary)/app.name
        contents = staged/'Contents'
        (contents/'MacOS').mkdir(parents=True)
        (contents/'Resources').mkdir()
        binary = contents/'MacOS/Kirby'
        binary.write_bytes(ENTRY)
        binary.chmod(0o755)
        (contents/'Resources/Kirby.icns').write_bytes(app_icon(project))
        (contents/'Info.plist').write_bytes(plistlib.dumps(dict(
            CFBundleIdentifier=BUNDLE_ID, CFBundleExecutable='Kirby', CFBundleName='Kirby',
            CFBundleDisplayName="Kirby's Epic Yarn", CFBundlePackageType='APPL',
            CFBundleIconFile='Kirby.icns', CFBundleVersion='1', CFBundleShortVersionString='1.0',
            LSMinimumSystemVersion=MINIMUM_MACOS, NSHighResolutionCapable=True)))
        yield
        staged.rename(app)


def install_play_app(root, destination, data_root):
    if root.parent != destination/'.kirby' or not re.fullmatch('[a-f0-9]{12}', root.name):
        raise ValueError('Invalid Mac installation folder')
    user_root = _user_revision(root, destination)
    app = destination/'Kirby.app'
    with _stage_app(app, root):
        settings = user_root/'local/user/settings.toml'
        if data_root is not None:
            if not settings.exists():
                _atomic(settings, b'[kirby]\nschema_version = 1\n')
            update_settings_data(settings, data_root)
        selection = f'{user_root.name}\n{root.name}\n'.encode('ascii')
        _atomic(root.parent/'play-selection', selection)
    return app
