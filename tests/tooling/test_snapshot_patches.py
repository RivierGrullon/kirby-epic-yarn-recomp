# SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
import build_native
from installer.inputs import build_keys


class SnapshotPatchTests(unittest.TestCase):
    def test_macos_patches_are_exclusive_to_the_macos_target(self):
        root = Path(__file__).resolve().parents[2]
        for component, names in {
            'aurora': ['10-readback-completion-notification.patch', '11-normalize-gx-clear-depth.patch'],
            'wiicompiled': ['10-macos-portable-cpu.patch'],
        }.items():
            shared = sorted((root/'patches'/component).glob('*.patch'))
            self.assertTrue(shared)
            self.assertTrue(set(names).isdisjoint(p.name for p in shared))
            for target in ('windows', 'linux'):
                with self.subTest(component=component, target=target):
                    self.assertEqual(list(build_native.snapshot_patches(root, component, target)), shared)
            mac = list(build_native.snapshot_patches(root, component, 'macos'))
            self.assertEqual(mac, shared + [root/'patches/macos'/component/name for name in names])

    @patch('installer.platforms.MACOS', True)
    def test_macos_patches_only_invalidate_the_macos_build_cache(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            def keys(target):
                return build_keys(root, {}, 'a'*64, target=target)
            before = {target: keys(target) for target in ('windows', 'linux', 'macos')}
            patch_file = root/'patches/macos/aurora/metal.patch'
            patch_file.parent.mkdir(parents=True)
            patch_file.write_text('metal only')
            for target in ('windows', 'linux'):
                self.assertEqual(keys(target), before[target])
            self.assertNotEqual(keys('macos')['translation'], before['macos']['translation'])

    def test_crlf_snapshot_and_patch_apply_without_changing_upstream(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            subprocess.run(['git','init',str(root)],check=True,capture_output=True)
            upstream=root/'vendor/source.cpp';upstream.parent.mkdir()
            upstream.write_bytes(b'int value = 1;\r\n')
            workspace=root/'local/snapshot';target=workspace/'runtime/source.cpp'
            target.parent.mkdir(parents=True)
            shutil.copyfile(upstream,target)
            diff=root/'change.patch'
            diff.write_bytes(b'--- a/runtime/source.cpp\r\n+++ b/runtime/source.cpp\r\n@@ -1 +1 @@\r\n-int value = 1;\r\n+int value = 2;\r\n')
            with patch.object(build_native,'ROOT',root):
                build_native.apply_snapshot_patch(diff,workspace)
                build_native.apply_snapshot_patch(diff,workspace)
            self.assertEqual(target.read_bytes(),b'int value = 2;\n')
            self.assertEqual(upstream.read_bytes(),b'int value = 1;\r\n')

    def test_snapshot_semantic_edits_are_preserved_on_patch_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            subprocess.run(['git','init',str(root)],check=True,capture_output=True)
            workspace=root/'snapshot';target=workspace/'runtime/source.cpp'
            target.parent.mkdir(parents=True);target.write_bytes(b'int value = 42;\n')
            diff=root/'change.patch';diff.write_text('--- a/runtime/source.cpp\n+++ b/runtime/source.cpp\n@@ -1 +1 @@\n-int value = 1;\n+int value = 2;\n')
            with patch.object(build_native,'ROOT',root),self.assertRaisesRegex(ValueError,'does not apply'):
                build_native.apply_snapshot_patch(diff,workspace)
            self.assertEqual(target.read_bytes(),b'int value = 42;\n')
