# SPDX-License-Identifier: GPL-3.0-only
"""Prepare native per-user tools for the macOS installation worker."""
import fcntl
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from installer.jobs import run_process
from installer.platforms import open_lock
from .toolchain import macos_architecture

# Release asset digests published by encounter/nod and mamba-org/micromamba-releases.
NOD = {
    'arm64': '524c0b27c0c4289e435df4474d288ea7e63d6a34814cc7c650231688dd1e53b4',
    'x86_64': 'd1e7ba904c2e557fafbd3bf2d9b75a7901a2bf1568c0fb3a505fca0f30b0a833',
}
MAMBA = {
    'arm64': 'c547639f5caf742236641c362746abb4a3505774753ecd08fe341643670c4c01',
    'x86_64': '8421462a1ef1df9f7acd114f9e2a24c1332ce4f4e29f44465b4acb44e2755172',
}


def fetch_binary(job, cache, name, url, digest):
    folder = cache / digest
    if folder.is_symlink():
        raise ValueError('Invalid macOS tool cache directory')
    folder.mkdir(exist_ok=True, mode=0o700)
    target = folder / name

    def matches(path):
        with path.open('rb') as stream:
            return hashlib.file_digest(stream, 'sha256').hexdigest() == digest

    if not target.is_symlink() and target.is_file() and os.access(target, os.X_OK) and matches(target):
        return target
    job.emit(dict(stage='prepare', state='started', detail=f'Downloading {name}'))
    with tempfile.TemporaryDirectory(dir=folder) as temporary:
        download = Path(temporary) / name
        run_process(job, ['/usr/bin/curl', '--fail', '--silent', '--show-error', '--location',
                          '--proto', '=https', '--proto-redir', '=https', '--retry', '2',
                          '--output', download, url])
        if not matches(download):
            raise ValueError(f'{name} download failed its SHA-256 check. Try again.')
        download.chmod(0o700)
        os.replace(download, target)
    return target


def configure_environment(prefix):
    # conda-forge's shell wrapper splits paths containing spaces. Use the
    # relocatable pkgconf executable directly, including for bare pkg-config calls.
    commands = prefix/'kirby-bin'
    commands.mkdir(exist_ok=True)
    pkg_config = commands/'pkg-config'
    if not pkg_config.exists():
        pkg_config.symlink_to('../bin/pkgconf.bin')
    dotnet = prefix/'lib/dotnet'
    os.environ['PATH'] = os.pathsep.join((str(commands), str(prefix/'bin'), str(dotnet),
                                          os.environ.get('PATH', os.defpath)))
    os.environ['DOTNET_ROOT'] = str(dotnet)
    os.environ['KIRBY_BUILD_PYTHON'] = str(prefix/'bin/python3')
    os.environ.setdefault('KIRBY_QT_PREFIX', str(prefix))


def prepare(job, root, *, image, build, archive=False, cache=None):
    """Return the private extractor and configure build tools in this worker only."""
    arch = macos_architecture()
    platform = 'osx-arm64' if arch == 'arm64' else 'osx-64'
    cache = cache or Path.home()/'Library/Application Support/KirbyNative/toolchains/macos'
    cache.mkdir(parents=True, exist_ok=True, mode=0o700)
    job.emit(dict(stage='prepare', state='started', detail='Preparing macOS tools'))
    with os.fdopen(open_lock(cache/'prepare.lock'), 'r+b') as lock:
        while True:
            job.check_cancel()
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except BlockingIOError:
                time.sleep(0.1)
        extractor = None
        if image:
            extractor = fetch_binary(job, cache, 'nodtool',
                f'https://github.com/encounter/nod/releases/download/v2.0.0-alpha.12/nodtool-macos-{arch}', NOD[arch])
        if build or archive:
            if build and subprocess.run(['/usr/bin/xcrun', '--find', 'clang++'],
                                        capture_output=True).returncode:
                raise ValueError('Install Apple Command Line Tools (xcode-select --install), then try again.')
            lockfile = root/'tools/macos'/f'{platform}.lock'
            identity = hashlib.sha256(lockfile.read_bytes()).hexdigest()
            prefix = cache / identity
            if prefix.is_symlink():
                raise ValueError('Invalid macOS build tools directory')
            marker = prefix/'.kirby-ready'
            required = ('bin/python3', 'bin/cmake', 'bin/ninja', 'bin/7z', 'bin/pkgconf.bin',
                        'lib/dotnet/dotnet', 'lib/cmake/Qt6/Qt6Config.cmake')
            if not marker.is_file() or not all((prefix/name).is_file() for name in required):
                mamba = fetch_binary(job, cache, 'micromamba',
                    f'https://github.com/mamba-org/micromamba-releases/releases/download/2.10.0-0/micromamba-{platform}',
                    MAMBA[arch])
                job.emit(dict(stage='prepare', state='started', detail='Installing verified macOS build tools'))
                # Conda embeds the final absolute prefix. Retry an interrupted installation
                # under the same lock, reusing verified downloads in the package cache.
                if prefix.exists():
                    shutil.rmtree(prefix)
                run_process(job, [mamba, '--no-rc', '--root-prefix', cache/'packages', 'create',
                                  '--yes', '--prefix', prefix, '--file', lockfile])
                if not all((prefix/name).is_file() for name in required):
                    raise ValueError('The macOS tools package is incomplete. Try again.')
                job.check_cancel()
                marker.touch()
            configure_environment(prefix)
        job.emit(dict(stage='prepare', state='complete', detail='macOS tools ready'))
        return extractor
