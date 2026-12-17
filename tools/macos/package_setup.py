#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Package the macOS installer and its source snapshot, without game data."""
import argparse
import json
import os
import shutil
from pathlib import Path
import plistlib
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from macos.toolchain import macos_architecture
from macos.play_app import MINIMUM_MACOS, app_icon
from package_portable import project_snapshot


def check_deployment_target(app, arch):
    """Check the bundled Mach-O files before signing, including PyQt's Qt kit."""
    maximum = tuple(map(int, MINIMUM_MACOS.split('.')))
    for directory in ('MacOS', 'Frameworks'):
        for binary in (app/'Contents'/directory).rglob('*'):
            if binary.is_symlink() or not binary.is_file():
                continue
            with binary.open('rb') as stream:
                if stream.read(4) not in (b'\xcf\xfa\xed\xfe', b'\xca\xfe\xba\xbe', b'\xca\xfe\xba\xbf'):
                    continue
            commands = subprocess.check_output(
                ['/usr/bin/vtool', '-arch', arch, '-show-build', binary], text=True)
            # Older Intel binaries use LC_VERSION_MIN_MACOSX instead of LC_BUILD_VERSION.
            version = re.search(r'^\s+(?:minos|version) (\d+)\.(\d+)', commands, re.MULTILINE)
            if not version or tuple(map(int, version.groups())) > maximum:
                raise ValueError(f'{binary.name} cannot target macOS {MINIMUM_MACOS}. '
                                 'Install the pinned tools/macos/requirements-setup.txt dependencies.')


def package(root, output, *, arch=None, qt_prefix=None, tool_paths=()):
    arch = macos_architecture(arch)
    root, output = Path(root).resolve(), Path(output).absolute()
    if output.suffix != '.zip' or output.exists():
        raise ValueError('Choose a new Setup ZIP destination')
    output.parent.mkdir(parents=True, exist_ok=True)
    # Build outside Finder-synced output directories, which can attach
    # Finder metadata while the app is being signed.
    with tempfile.TemporaryDirectory(prefix='kirby-setup-') as temporary:
        stage = Path(temporary)
        icon = stage/'Kirby.icns'
        icon.write_bytes(app_icon(root))
        subprocess.run([sys.executable, '-m', 'PyInstaller', '--noconfirm', '--clean',
                        '--windowed', '--onedir', '--name', 'Kirby Setup', '--target-arch', arch,
                        '--icon', icon,
                        '--osx-bundle-identifier', 'dev.portinglab.kirby.setup',
                        '--distpath', stage/'dist', '--workpath', stage/'work',
                        '--specpath', stage, 'tools/setup_gui.py'], cwd=root, check=True,
                       env=dict(os.environ, PYINSTALLER_CONFIG_DIR=str(stage/'cache')))
        app = stage/'dist/Kirby Setup.app'
        check_deployment_target(app, arch)
        info_path = app/'Contents/Info.plist'
        info = plistlib.loads(info_path.read_bytes())
        info['LSMinimumSystemVersion'] = MINIMUM_MACOS
        info_path.write_bytes(plistlib.dumps(info))
        # Clear inherited Finder metadata before adding the read-only Git snapshot.
        subprocess.run(['xattr', '-cr', app], check=True)
        resources = app/'Contents/Resources'
        revision = project_snapshot(root, resources/'project')
        (resources/'revision').write_text(revision+'\n', encoding='ascii')
        if qt_prefix is not None:
            (resources/'local-toolchain.json').write_text(json.dumps({
                'qt_prefix': str(Path(qt_prefix).resolve()),
                'tool_paths': [str(Path(path).resolve()) for path in tool_paths],
            }), encoding='utf-8')
        subprocess.run(['codesign', '--force', '--deep', '--sign', '-', app], check=True)
        subprocess.run(['codesign', '--verify', '--deep', '--strict', app], check=True)
        staged_zip = stage/'setup.zip'
        subprocess.run(['ditto', '-c', '-k', '--keepParent', app, staged_zip], check=True)
        unpacked = stage/'unpacked'
        subprocess.run(['ditto', '-x', '-k', staged_zip, unpacked], check=True)
        executable = unpacked/'Kirby Setup.app/Contents/MacOS/Kirby Setup'
        subprocess.run([executable, '--self-test'], cwd=unpacked,
                       env=dict(os.environ, QT_QPA_PLATFORM='offscreen'), timeout=60, check=True)
        # Finder starts this same binary with pipes for the JSON worker.
        # Check the packaged worker independently from the Qt window smoke test.
        subprocess.run([executable, '--setup-worker', '--help'], cwd=unpacked,
                       stdout=subprocess.DEVNULL, timeout=30, check=True)
        with tempfile.TemporaryDirectory(prefix='.kirby-zip-', dir=output.parent) as publish:
            candidate = Path(publish)/output.name
            shutil.copyfile(staged_zip, candidate)
            os.link(candidate, output)
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--arch', choices=('x86_64', 'arm64'))
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--local-qt-prefix', type=Path, help='Qt SDK for a package used on this Mac only')
    parser.add_argument('--local-tool-path', type=Path, action='append', default=[])
    args = parser.parse_args()
    try:
        print(package(Path(__file__).resolve().parents[2], args.output, arch=args.arch,
                      qt_prefix=args.local_qt_prefix, tool_paths=args.local_tool_path))
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f'ERROR: {error}\n')


if __name__ == '__main__':
    main()
