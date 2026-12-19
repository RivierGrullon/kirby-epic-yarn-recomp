# SPDX-License-Identifier: GPL-3.0-only
"""Carry progress forward and reclaim compiler outputs from sibling Setup installs."""
from dataclasses import dataclass
import errno
import os
from pathlib import Path
import re
import shutil
import tempfile

from build_layout import BuildLayout, windows_build_cache
from .installations import read_json
from .jobs import lock_workspace
from .platforms import WINDOWS, is_link, open_read

SAVE = Path('local/user/nand/title/00010000/524b3545/data')


@dataclass(frozen=True)
class SaveCandidate:
    root: Path
    modified_ns: int


def _unlinked(root, relative):
    path = root
    for part in Path(relative).parts:
        path /= part
        if is_link(path):
            raise ValueError(f'Unexpected link in installation: {path}')
    return path


def _is_setup_version(root):
    """Only consider Setup's own 12-digit directories with matching full pins."""
    if (root.parent.name != '.kirby' or not re.fullmatch('[0-9a-f]{12}', root.name)
            or is_link(root.parent) or is_link(root) or not root.is_dir()):
        return False
    marker = _unlinked(root, 'local/setup/source.json')
    if not marker.is_file():
        return False
    record = read_json(marker)
    return (isinstance(record, dict) and set(record) == {'revision'}
            and isinstance(record['revision'], str)
            and re.fullmatch(root.name+'[0-9a-f]{28}', record['revision']) is not None)


def previous_versions(root):
    if root.parent.name != '.kirby' or is_link(root.parent) or is_link(root):
        return
    for old in root.parent.iterdir():
        try:
            if old != root and _is_setup_version(old):
                yield old
        except (OSError, ValueError, RecursionError):
            continue  # Unreadable or unrelated folders are never cleanup targets.


def _copy_permissions(source, target):
    # Same four ISFS bytes as launcher/save_manager.cpp, including on directories.
    if WINDOWS:
        try:
            with open(str(source)+':kirby.isfs', 'rb') as stream:
                data = stream.read(5)
        except FileNotFoundError:
            return
    elif hasattr(os, 'getxattr'):
        try:
            data = os.getxattr(source, 'user.kirby.isfs', follow_symlinks=False)
        except OSError as error:
            if error.errno in (errno.ENODATA, errno.ENOTSUP):
                return
            raise
    else:
        return
    if len(data) != 4 or any(value > 3 for value in data[:3]):
        raise ValueError(f'Invalid save permissions: {source}')
    if WINDOWS:
        with open(str(target)+':kirby.isfs', 'wb') as stream:
            stream.write(data)
    else:
        os.setxattr(target, 'user.kirby.isfs', data, follow_symlinks=False)


def _copy_save_tree(source, target):
    if is_link(source):
        raise ValueError(f'Unexpected link in save: {source}')
    before = source.stat()
    if source.is_dir():
        target.mkdir(mode=0o700)
        for entry in source.iterdir():
            _copy_save_tree(entry, target/entry.name)
    elif source.is_file():
        with os.fdopen(open_read(source), 'rb') as src, target.open('xb') as dst:
            shutil.copyfileobj(src, dst)
    else:
        raise ValueError(f'Unsupported save entry: {source}')
    _copy_permissions(source, target)
    after = source.stat()
    if (before.st_ino, before.st_size, before.st_mtime_ns) != (after.st_ino, after.st_size, after.st_mtime_ns):
        raise ValueError('The save changed during setup. Close the game and try again.')
    os.utime(target, ns=(before.st_atime_ns, before.st_mtime_ns))


def save_candidates(root):
    """List saves newest first, keeping separate versions even when timestamps match."""
    candidates = []
    for old in previous_versions(root):
        try:
            save = _unlinked(old, SAVE/'FLF.bin')
        except (ValueError, NotADirectoryError):
            continue
        if save.is_file():
            info = save.stat()
            if info.st_size:
                candidates.append(SaveCandidate(old, info.st_mtime_ns))
    return sorted(candidates, key=lambda item: (-item.modified_ns, item.root.name))


def migrate_save(root, choose=None):
    """Publish one complete save, never merging with or replacing existing progress."""
    target = _unlinked(root, SAVE)
    if target.exists() and any(target.iterdir()):
        return None
    candidates = save_candidates(root)
    if not candidates:
        return None
    if len(candidates) == 1:
        selected = candidates[0]
    else:
        selected = choose(candidates) if choose else None
        if selected is None:
            return None
        # The dialog may have been open for a while. Never substitute a different save.
        target = _unlinked(root, SAVE)
        if target.exists() and any(target.iterdir()):
            return None
        if selected not in candidates or selected not in save_candidates(root):
            raise ValueError('The save changed during setup. Close the game and try again.')
    old = selected.root
    target.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    with tempfile.TemporaryDirectory(prefix='.save-', dir=target.parent) as temporary:
        staged = Path(temporary)/'data'
        _copy_save_tree(old/SAVE, staged)
        if not (staged/'FLF.bin').is_file() or not (staged/'FLF.bin').stat().st_size:
            raise ValueError('The save changed during setup. Close the game and try again.')
        if target.exists():
            target.rmdir()  # Only an empty directory can be replaced on Windows.
        staged.rename(target)
    return old


def _cache_paths(root):
    local = _unlinked(root, 'local/setup/builds')
    if local.is_dir():
        yield from local.glob('cache-*')
    if WINDOWS:
        shared = windows_build_cache()
        if not is_link(shared) and shared.is_dir():
            for path in shared.iterdir():
                if re.fullmatch('[0-9a-f]{16}', path.name):
                    yield path


def _remove_cache(layout):
    # Preserve the ownership marker until every output has gone. A locked file
    # then leaves a recognizable cache that a later Setup can finish removing.
    marker = layout.stage/'.layout.json'
    for entry in layout.stage.iterdir():
        if entry != marker and (entry not in layout.outputs or is_link(entry) or not entry.is_dir()):
            raise ValueError(f'Unexpected file in build cache: {entry}')
    for directory in layout.outputs:
        if directory.exists():
            shutil.rmtree(directory)
    marker.unlink()
    layout.stage.rmdir()


def clean_locked_caches(root, protected, report):
    """Remove only owned caches while the caller holds this version's workspace lock."""
    removed = 0
    try:
        if not _is_setup_version(root) or not (root/'local/setup/project-id').is_file():
            return 0
        protected = [Path(path).resolve() for path in protected]
        for path in _cache_paths(root):
            try:
                layout = BuildLayout(root, path)
                if not layout.owns_cache() or any(p.is_relative_to(layout.stage) for p in protected):
                    continue
                _remove_cache(layout)
                removed += 1
            except (OSError, ValueError, RuntimeError) as error:
                report(f'{path}: {error}')
    except (OSError, ValueError, RuntimeError) as error:
        report(f'{root}: {error}')
    return removed


def clean_previous_caches(root, protected, report):
    """Cleanup is optional and cannot invalidate a successfully published game."""
    removed = 0
    try:
        for old in previous_versions(root):
            try:
                with lock_workspace(old/'local/setup'):
                    removed += clean_locked_caches(old, protected, report)
            except (OSError, ValueError) as error:
                report(f'{old}: {error}')
    except (OSError, ValueError) as error:
        report(str(error))
    return removed
