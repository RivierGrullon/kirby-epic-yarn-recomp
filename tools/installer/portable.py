# SPDX-License-Identifier: GPL-3.0-only
"""Private Linux build tools; no host interpreter or container engine required.

PRoot translates paths for build/extraction subprocesses only. It is not a
security sandbox. Native game verification runs on the host, outside PRoot.
"""
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import xml.etree.ElementTree as ET


def validate_translator_security(targets, translator):
    """Reject prebuilt translators that match the source pin but predate its backport."""
    try:
        reference = ET.parse(targets).getroot().find(".//PackageReference[@Update='YamlDotNet']")
        expected = reference.attrib['Version']
        libraries = json.loads((translator/'Translator.Cli.deps.json').read_text(encoding='utf-8'))['libraries']
        versions = [name for name in libraries if name.lower().startswith('yamldotnet/')]
        if versions == ['YamlDotNet/'+expected] and (translator/'YamlDotNet.dll').is_file():
            return
    except (OSError, ValueError, KeyError, AttributeError, TypeError, ET.ParseError):
        pass
    raise ValueError('Prebuilt translator does not contain the patched YamlDotNet; rebuild Linux tools')


class PortableTools:
    REQUIRED = ('proot', 'rootfs/usr/bin/python3.12', 'rootfs/usr/bin/git',
                'rootfs/usr/bin/clang', 'rootfs/usr/bin/cmake', 'rootfs/usr/bin/ninja',
                'rootfs/usr/bin/7z', 'rootfs/usr/bin/dolphin-tool', 'rootfs/usr/bin/dotnet')

    @classmethod
    def find(cls, root):
        base = (Path(root).resolve()/'tools/runtime').resolve()
        from .toolchain_download import cached_toolchain
        cached = cached_toolchain(base)
        if cached is not None:
            tools = cls.from_base(root, cached[0])
            if tools is None:
                raise ValueError('Cached toolchain manifest is missing')
            if tools.image_id != cached[1]:
                raise ValueError('Cached toolchain identity mismatch')
            return tools
        return cls.from_base(root, base)

    @classmethod
    def from_base(cls, root, base):
        base = Path(base).resolve()
        marker = base/'toolchain.json'
        if not marker.exists() and not marker.is_symlink():
            return None
        if marker.is_symlink() or not marker.is_file() or marker.stat().st_size > 131072:
            raise ValueError('Invalid portable toolchain manifest')
        record = json.loads(marker.read_text(encoding='utf-8'))
        if (not isinstance(record, dict) or record.get('version') != 1 or record.get('platform') != 'linux-x86_64'
                or not isinstance(record.get('image_id'), str)
                or not re.fullmatch('[a-f0-9]{64}', record['image_id'])
                or not isinstance(record.get('files'), dict)
                or not set(cls.REQUIRED).issubset(record['files'])):
            raise ValueError('Incomplete portable Linux toolchain')
        for name, expected in record['files'].items():
            path = PurePosixPath(name)
            if (not name or path.is_absolute() or '..' in path.parts or '\\' in name
                    or not (base/name).resolve().is_relative_to(base)):
                raise ValueError('Invalid portable tool path')
            target = base/name
            if (not isinstance(expected, str) or not re.fullmatch('[a-f0-9]{64}', expected)
                    or not target.is_file()):
                raise ValueError('Missing portable tool: '+name)
            with target.open('rb') as stream:
                if hashlib.file_digest(stream, 'sha256').hexdigest() != expected:
                    raise ValueError('Portable tool checksum mismatch: '+name)
        if (base/'rootfs').is_symlink() or not (base/'rootfs').is_dir():
            raise ValueError('Invalid portable root filesystem')
        if 'translator_revision' in record:
            dependencies = json.loads((Path(root)/'dependencies.json').read_text())
            if record['translator_revision'] != dependencies['wiicompiled']['commit']:
                raise ValueError('Prebuilt translator revision does not match project dependencies')
            translator = 'rootfs/opt/kirby-translator'
            if not all(f'{translator}/{name}' in record['files']
                       for name in ('Translator.Cli.dll', 'Translator.Cli.deps.json', 'YamlDotNet.dll')):
                raise ValueError('Prebuilt translator or its dependencies are missing from toolchain manifest')
            validate_translator_security(Path(root)/'tools/translator-security.targets', base/translator)
        return cls(Path(root).resolve(), base, record['image_id'])

    def __init__(self, root, base, image_id):
        self.root, self.base, self.image_id = root, base, image_id

    def command(self, arguments, *, binds=()):
        if not arguments:
            raise ValueError('A portable tool command is required')
        temporary = self.root/'local/setup/portable-tmp'
        temporary.mkdir(parents=True, exist_ok=True, mode=0o700)
        if temporary.is_symlink():
            raise ValueError('Portable temporary directory must not be a symlink')
        runtime = temporary/'kirby-runtime'
        if runtime.is_symlink():
            raise ValueError('Portable runtime directory must not be a symlink')
        runtime.mkdir(exist_ok=True, mode=0o700)
        runtime.chmod(0o700)
        paths = [(self.root, '/workspace'), (self.root, str(self.root)),
                 (temporary, '/tmp')]
        for path in binds:
            path = Path(path).resolve(strict=True)
            if not path.is_relative_to(self.root):
                paths.append((path, str(path)))
        command = [str(self.base/'proot'), '-r', str(self.base/'rootfs')]
        for path in ('/dev', '/proc', '/sys', '/etc/resolv.conf', '/etc/hosts'):
            if Path(path).exists():
                command += ['-b', path+':'+path+'!']
        for source, destination in dict.fromkeys(paths):
            if ':' in str(source) or ':' in destination:
                raise ValueError('Portable setup paths cannot contain a colon')
            command += ['-b', str(source)+':'+destination]
        return [*command, '-w', '/workspace', *map(os.fspath, arguments)]

    def environment(self, inherited=None):
        env = dict(os.environ if inherited is None else inherited)
        for name in list(env):
            if name.startswith(('PYTHON', 'SDL_', 'VK_', '__GL', '__NV', 'LD_')) or name in (
                    'DISPLAY', 'WAYLAND_DISPLAY', 'DOTNET_ROOT', 'GIT_CONFIG_COUNT'):
                env.pop(name, None)
        env.update(PATH='/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin',
                   LD_LIBRARY_PATH=str(self.base/'lib'), HOME='/tmp/kirby-build-home',
                   TMPDIR='/tmp', XDG_RUNTIME_DIR='/tmp/kirby-runtime',
                   DOTNET_CLI_TELEMETRY_OPTOUT='1', DOTNET_NOLOGO='1',
                   GIT_CONFIG_COUNT='1', GIT_CONFIG_KEY_0='safe.directory', GIT_CONFIG_VALUE_0='/workspace')
        env.pop('KIRBY_TRANSLATOR_DLL', None)
        if (self.base/'rootfs/opt/kirby-translator/Translator.Cli.dll').is_file():
            env['KIRBY_TRANSLATOR_DLL'] = '/opt/kirby-translator/Translator.Cli.dll'
        return env
