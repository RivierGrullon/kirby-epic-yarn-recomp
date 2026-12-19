# SPDX-License-Identifier: GPL-3.0-only
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
from build_layout import BuildLayout, cache_directory_name
from installer.jobs import Job
from installer.upgrades import SAVE, clean_locked_caches, clean_previous_caches, migrate_save, save_candidates


class UpgradeTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name).resolve()
        self.shared = self.base/'shared'
        self.enterContext(patch('build_layout.windows_build_cache', return_value=self.shared))
        self.enterContext(patch('installer.upgrades.windows_build_cache', return_value=self.shared))
        self.current = self.revision('a')
        self.old = self.revision('b')
        self.warnings = []

    def revision(self, digit):
        root = self.base/'.kirby'/(digit*12)
        setup = root/'local/setup'
        setup.mkdir(parents=True)
        (setup/'source.json').write_text(json.dumps(dict(revision=digit*40)))
        return root

    def save(self, root, data, time):
        folder = root/SAVE
        folder.mkdir(parents=True)
        (folder/'FLF.bin').write_bytes(data)
        os.utime(folder/'FLF.bin', (time, time))
        return folder

    def test_latest_complete_save_is_copied_once_with_its_permissions(self):
        self.save(self.revision('c'), b'older', 100)
        self.save(self.revision('d'), b'', 300)
        unknown = self.revision('e')
        (unknown/'local/setup/source.json').write_text(json.dumps(dict(revision='1'*40)))
        self.save(unknown, b'unrelated', 400)
        source = self.save(self.old, b'progress', 200)
        (source/'extra').mkdir()
        (source/'extra/banner.bin').write_bytes(b'banner')
        target = self.current/SAVE
        target.mkdir(parents=True)
        permissions = {Path('.'): b'\x03\x03\x03\x00', Path('FLF.bin'): b'\x03\x01\x00\x00'}
        for name, data in permissions.items():
            if os.name == 'nt':
                Path(str(source/name)+':kirby.isfs').write_bytes(data)
            elif hasattr(os, 'setxattr'):
                os.setxattr(source/name, 'user.kirby.isfs', data)
        self.assertEqual(migrate_save(self.current, lambda candidates: candidates[0]), self.old)
        self.assertEqual((target/'extra/banner.bin').read_bytes(), b'banner')
        self.assertEqual((target/'FLF.bin').read_bytes(), b'progress')
        for name, data in permissions.items():
            if os.name == 'nt':
                self.assertEqual(Path(str(target/name)+':kirby.isfs').read_bytes(), data)
            elif hasattr(os, 'getxattr'):
                self.assertEqual(os.getxattr(target/name, 'user.kirby.isfs'), data)
        (target/'FLF.bin').write_bytes(b'current')
        self.assertIsNone(migrate_save(self.current))
        self.assertEqual((target/'FLF.bin').read_bytes(), b'current')
        self.assertEqual((source/'FLF.bin').read_bytes(), b'progress')

    def test_source_selection_preserves_distinct_versions_and_never_falls_back(self):
        first = self.save(self.old, b'first', 200)
        other = self.revision('c')
        self.save(other, b'other', 200)
        self.assertEqual([item.root for item in save_candidates(self.current)], [self.old, other])
        self.assertIsNone(migrate_save(self.current, lambda candidates: None))
        self.assertFalse((self.current/SAVE).exists())

        def removed_during_selection(candidates):
            (first/'FLF.bin').unlink()
            return candidates[0]

        with self.assertRaisesRegex(ValueError, 'save changed'):
            migrate_save(self.current, removed_during_selection)
        self.assertFalse((self.current/SAVE).exists())

    def test_destination_created_during_selection_is_preserved(self):
        self.save(self.old, b'old', 200)
        self.save(self.revision('c'), b'other', 100)

        def played_during_selection(candidates):
            self.save(self.current, b'new game', 300)
            return candidates[0]

        self.assertIsNone(migrate_save(self.current, played_during_selection))
        self.assertEqual((self.current/SAVE/'FLF.bin').read_bytes(), b'new game')

    def test_copy_error_leaves_original_and_no_partial_target(self):
        source = self.save(self.old, b'original', 200)
        with patch('installer.upgrades.shutil.copyfileobj', side_effect=OSError('disk full')):
            with self.assertRaisesRegex(OSError, 'disk full'):
                migrate_save(self.current)
        self.assertFalse((self.current/SAVE).exists())
        self.assertEqual(list((self.current/SAVE).parent.iterdir()), [])
        self.assertEqual((source/'FLF.bin').read_bytes(), b'original')

    def cache(self, root, digit='1', *, external=False):
        key = digit*64
        path = (self.shared/cache_directory_name(root, key) if external
                else root/'local/setup/builds'/('cache-'+key))
        layout = BuildLayout(root, path, cache_key=key)
        layout.ensure()
        (layout.generated/'game.cpp').write_text('generated')
        return path

    def clean(self, *protected):
        return clean_previous_caches(self.current, protected, self.warnings.append)

    def test_cleanup_only_removes_owned_old_caches_and_honors_job_lock(self):
        original = self.save(self.old, b'original', 200)
        old = self.cache(self.old)
        keep = [self.cache(self.current), original/'FLF.bin', self.cache(self.old, '2')]
        (keep[-1]/'.layout.json').unlink()
        keep.append(self.cache(self.old, '3'))
        (keep[-1]/'.layout.json').write_bytes((keep[0]/'.layout.json').read_bytes())
        unknown = self.revision('c')
        (unknown/'local/setup/source.json').unlink()
        keep.append(self.cache(unknown))
        data = self.cache(self.old, '4')
        keep.append(data)
        with Job(self.old/'local/setup', 'busy', lambda _: None):
            self.assertEqual(self.clean(), 0)
            self.assertTrue(old.exists())
        self.assertTrue(self.warnings)
        self.warnings.clear()
        self.assertEqual(self.clean(data/'generated'), 1)
        self.assertFalse(old.exists())
        self.assertEqual(self.clean(data/'generated'), 0)
        self.assertTrue(all(entry.exists() for entry in keep))
        self.assertEqual(self.warnings, [])

    def test_windows_cache_checks_installation_token_key_and_directory_name(self):
        with patch('build_layout.WINDOWS', True), patch('installer.upgrades.WINDOWS', True):
            old = self.cache(self.old, external=True)
            current = self.cache(self.current, external=True)
            foreign = self.cache(self.old, '2', external=True)
            marker = foreign/'.layout.json'
            record = json.loads(marker.read_text())
            record['cache_key'] = '3'*64
            marker.write_text(json.dumps(record))
            self.assertEqual(self.clean(), 1)
            self.assertFalse(old.exists())
            self.assertTrue(current.exists())
            self.assertTrue(foreign.exists())

    def test_current_cleanup_handles_windows_and_local_caches_under_existing_lock(self):
        with patch('build_layout.WINDOWS', True), patch('installer.upgrades.WINDOWS', True):
            old = self.cache(self.old, external=True)
            shared = self.cache(self.current, external=True)
            local = self.cache(self.current)
            protected = self.cache(self.current, '2')
            with Job(self.current/'local/setup', 'finalize', lambda _: None):
                removed = clean_locked_caches(self.current, [protected/'generated'], self.warnings.append)
            self.assertEqual(removed, 2)
            self.assertEqual(self.warnings, [])
            self.assertFalse(shared.exists())
            self.assertFalse(local.exists())
            self.assertTrue(protected.is_dir())
            self.assertTrue(old.is_dir())

    def test_partial_cleanup_keeps_ownership_and_unexpected_files_are_protected(self):
        cache = self.cache(self.old)
        other = self.cache(self.old, '2')
        (other/'personal').write_bytes(b'keep')
        with patch('installer.upgrades.shutil.rmtree', side_effect=PermissionError('in use')):
            self.assertEqual(self.clean(), 0)
        self.assertTrue((cache/'.layout.json').is_file())
        self.assertTrue(self.warnings)
        self.assertEqual(self.clean(), 1)
        self.assertFalse(cache.exists())
        self.assertEqual((other/'personal').read_bytes(), b'keep')

    @unittest.skipIf(os.name == 'nt', 'POSIX build workspace layout')
    def test_workspace_links_are_removed_without_following_them(self):
        cache = self.cache(self.old)
        workspace = cache/'native-workspace'
        workspace.mkdir()
        # build_native.py links the runtime snapshot to the generated sources.
        (workspace/'generated').symlink_to('../generated', target_is_directory=True)
        save = self.save(self.old, b'progress', 200)
        (workspace/'external').symlink_to(save, target_is_directory=True)
        self.assertEqual(self.clean(), 1)
        self.assertFalse(cache.exists())
        self.assertEqual((save/'FLF.bin').read_bytes(), b'progress')

    @unittest.skipIf(os.name == 'nt', 'symlinks require Windows developer privileges')
    def test_links_cannot_redirect_migration_or_deletion(self):
        source = self.save(self.old, b'original', 200)
        (source/'link').symlink_to(self.base, target_is_directory=True)
        with self.assertRaisesRegex(ValueError, 'link'):
            migrate_save(self.current)
        self.assertFalse((self.current/SAVE).exists())
        cache = self.cache(self.old)
        outside = self.base/'outside'
        cache.rename(outside)
        cache.symlink_to(outside, target_is_directory=True)
        self.assertEqual(self.clean(), 0)
        self.assertTrue((outside/'generated/game.cpp').is_file())
