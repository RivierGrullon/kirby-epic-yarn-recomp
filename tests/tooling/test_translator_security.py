# SPDX-License-Identifier: GPL-3.0-only
"""Regression for issue #53; the opt-in integration test requires .NET 8 and NuGet."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import kirby
from build_layout import BuildLayout

TARGETS = Path('tools/translator-security.targets')
PROJECT = Path('translator/src/Translator.Cli/Translator.Cli.csproj')
VERSION = '18.1.2'
IMPORT = '-p:CustomAfterMicrosoftCommonTargets='


class TranslatorSecurityTests(unittest.TestCase):
    def test_backport_only_updates_yaml_dependency(self):
        root = ET.parse(ROOT / TARGETS).getroot()
        self.assertEqual(root.tag, 'Project')
        self.assertEqual(list(root.iter('PropertyGroup')), [])
        self.assertEqual([item.attrib for item in root.iter('PackageReference')],
                         [{'Update': 'YamlDotNet', 'Version': VERSION}])
        recipe = (ROOT / 'tools/Containerfile.portable').read_text()
        self.assertIn('COPY translator-security.targets /opt/kirby-translator-security.targets', recipe)
        self.assertIn(IMPORT + '/opt/kirby-translator-security.targets', recipe)
        pin = json.loads((ROOT / 'dependencies.json').read_text())['wiicompiled']
        self.assertIn(pin['commit'], recipe)

    def test_staged_and_normal_build_import_backport_without_suppressing_audit(self):
        with tempfile.TemporaryDirectory(prefix='kirby translator ') as directory:
            root = Path(directory)
            targets = root / TARGETS
            targets.parent.mkdir()
            shutil.copy2(ROOT / TARGETS, targets)
            project = root / 'vendor/wiicompiled' / PROJECT
            project.parent.mkdir(parents=True)
            project.write_text('unchanged source')
            for stage in (None, root / 'local/setup/builds/test'):
                layout = BuildLayout(root, stage)

                def fake_build(name, command, **kwargs):
                    self.assertEqual(name, 'translator-build')
                    self.assertEqual(command[:3], ['dotnet', 'build', project])
                    self.assertIn(IMPORT + str(targets), command)
                    self.assertIn('--disable-build-servers', command)
                    self.assertFalse(any(any(key in str(arg).lower() for key in
                        ('nugetaudit', 'nowarn', 'warningsnotaserrors', 'treatwarningsaserrors'))
                        for arg in command))
                    if stage is None:
                        dll = project.parent / 'bin/Release/net8.0/Translator.Cli.dll'
                    else:
                        scratch = Path(command[command.index('--artifacts-path') + 1])
                        dll = scratch / 'bin/Translator.Cli/release/Translator.Cli.dll'
                    dll.parent.mkdir(parents=True)
                    dll.write_bytes(b'fixture')

                with self.subTest(stage=stage), patch.object(kirby, 'ROOT', root), \
                        patch.dict(os.environ, {'KIRBY_TRANSLATOR_DLL': ''}), \
                        patch.object(kirby, 'run_logged', side_effect=fake_build):
                    self.assertTrue(kirby.translator(layout=layout)[1].is_file())
                self.assertEqual(project.read_text(), 'unchanged source')

            targets.unlink()
            with patch.object(kirby, 'ROOT', root), \
                    patch.dict(os.environ, {'KIRBY_TRANSLATOR_DLL': ''}), \
                    patch.object(kirby, 'run_logged') as build:
                with self.assertRaisesRegex(ValueError, 'security targets not found'):
                    kirby.translator()
                build.assert_not_called()


@unittest.skipUnless(os.environ.get('KIRBY_TEST_TRANSLATOR_BUILD') == '1',
                     'Set KIRBY_TEST_TRANSLATOR_BUILD=1 to build the pinned upstream translator')
class TranslatorSecurityIntegration(unittest.TestCase):
    def test_real_restore_build_publish_and_yaml_profile(self):
        # No game files are required. CI fetches only the exact upstream checkout.
        pin = json.loads((ROOT / 'dependencies.json').read_text())['wiicompiled']
        with tempfile.TemporaryDirectory(prefix='kirby translator ') as directory:
            root = Path(directory)
            checkout = root / 'vendor/wiicompiled'
            targets = root / TARGETS
            targets.parent.mkdir()
            shutil.copy2(ROOT / TARGETS, targets)
            source = os.environ.get('KIRBY_TRANSLATOR_TEST_SOURCE')
            if source:
                # Local verification can reuse an already-fetched pin, not its build outputs.
                subprocess.run(['git', 'clone', '--no-hardlinks', '--no-checkout', source, str(checkout)], check=True)
            else:
                subprocess.run(['git', 'init', str(checkout)], check=True)
                subprocess.run(['git', '-C', str(checkout), 'fetch', '--depth=1', pin['url'], pin['commit']], check=True)
            subprocess.run(['git', '-C', str(checkout), '-c', 'core.autocrlf=false',
                            'checkout', '--detach', pin['commit']], check=True)
            project = checkout / PROJECT
            original = project.read_bytes()
            self.assertIn(b'Version="15.1.2"', original)
            # Validate evaluated restore metadata, not just the authored XML.
            evaluated = json.loads(subprocess.check_output(
                ['dotnet', 'msbuild', str(project), '-nologo', IMPORT + str(targets),
                 '-getItem:PackageReference', '-getProperty:NuGetAudit,TreatWarningsAsErrors'],
                text=True))
            self.assertEqual(evaluated['Properties'], {'NuGetAudit': 'true', 'TreatWarningsAsErrors': 'true'})
            packages = evaluated['Items']['PackageReference']
            self.assertEqual([(p['Identity'], p['Version']) for p in packages], [('YamlDotNet', VERSION)])

            # A harmless, synthetic input suffices for the CLI's info/profile parser.
            (root / 'fixture.dol').write_bytes(b'synthetic smoke test; not game data')
            profile = root / 'test profile.yml'
            profile.write_text('schema_version: 1\nproject:\n  id: security-fixture\n'
                               '  display_name: Security fixture\ninputs:\n  dol:\n    path: fixture.dol\n',
                               encoding='utf-8')

            def verify(command):
                dll = Path(command[1])
                deps = json.loads(dll.with_suffix('.deps.json').read_text(encoding='utf-8'))
                self.assertEqual([name for name in deps['libraries'] if name.startswith('YamlDotNet/')],
                                 ['YamlDotNet/' + VERSION])
                output = subprocess.check_output([*map(str, command), 'info', '--project', str(profile)],
                                                 text=True)
                self.assertIn('Security fixture (security-fixture)', output)

            with patch.object(kirby, 'ROOT', root), patch.dict(os.environ, {'KIRBY_TRANSLATOR_DLL': ''}):
                # Both developer and installer paths, including the separate scratch artifacts.
                verify(kirby.translator())
                verify(kirby.translator(layout=BuildLayout(root, root / 'local/setup/builds/test')))
            # Same publish switches as Containerfile.portable, without requiring a container.
            published = root / 'published'
            subprocess.run(['dotnet', 'publish', str(project), '-c', 'Release', '--self-contained', 'false',
                            '-p:UseAppHost=false', '--disable-build-servers', IMPORT + str(targets),
                            '-o', str(published)], check=True)
            verify(['dotnet', published / 'Translator.Cli.dll'])
            self.assertEqual(project.read_bytes(), original)
            self.assertEqual(subprocess.check_output(['git', '-C', str(checkout), 'status',
                                                      '--porcelain'], text=True).strip(), '')


if __name__ == '__main__':
    unittest.main()
