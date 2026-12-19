# SPDX-License-Identifier: GPL-3.0-only
"""Output locations for developer builds and owned, isolated setup stages."""
import hashlib
import json
import os
from pathlib import Path
import re
import uuid

from installer.platforms import WINDOWS, is_link, open_read


def windows_build_cache():
    local = os.environ.get('LOCALAPPDATA') or Path.home()/'AppData/Local'
    return Path(local).absolute()/'KirbyNative/b'


def cache_directory_name(root, key):
    return _cache_name(root, checkout_token(root), key)


def _cache_name(root, token, key):
    if not isinstance(key, str) or not re.fullmatch('[0-9a-f]{64}', key):
        raise ValueError('Invalid Windows build cache key')
    # CMake stores absolute source paths. Separate installations also have separate job locks.
    identity = [os.path.normcase(str(root)), token, key]
    return hashlib.sha256(json.dumps(identity).encode()).hexdigest()[:16]


def checkout_token(root):
    # Device/inode identities differ between a host and its container bind mount.
    token_path=root/'local/setup/project-id'
    try:
        fd=os.open(token_path,os.O_CREAT|os.O_EXCL|os.O_WRONLY|getattr(os,'O_NOFOLLOW',0),0o600)
    except FileExistsError:
        pass
    else:
        with os.fdopen(fd,'w',encoding='ascii') as stream:
            stream.write(uuid.uuid4().hex+'\n');stream.flush();os.fsync(stream.fileno())
    return _read_token(root)


def _read_token(root):
    with os.fdopen(open_read(root/'local/setup/project-id'),'r',encoding='ascii') as stream:
        token=stream.read(34).strip()
    if not re.fullmatch('[a-f0-9]{32}',token):
        raise ValueError('Invalid checkout ownership token')
    return token


class BuildLayout:
    def __init__(self, root, stage_root=None, *, cache_key=None):
        self.root=Path(root).resolve()
        self.cache_key=cache_key
        self.stage=Path(os.path.abspath(stage_root)) if stage_root is not None else None
        if self.stage is None:
            self.generated=self.root/'generated'
            self.metadata=self.root/'local'
            self.logs=self.root/'build-logs'
            self.workspace=self.root/'local/native-workspace'
            self.build=self.root/'build/native'
            self.translator_artifacts=None
        else:
            self._check_stage()
            self.generated=self.stage/'generated'
            self.metadata=self.stage/'metadata'
            self.logs=self.stage/'logs'
            self.workspace=self.stage/'native-workspace'
            self.build=self.stage/'build'
            self.translator_artifacts=self.stage/'translator'
            self.outputs = (self.workspace, self.build, self.generated, self.translator_artifacts,
                            self.logs, self.metadata)

    def _check_stage(self):
        # Check the supplied path before resolving: resolve() would hide a
        # symlink or junction. Then use the same spelling as the resolved root,
        # including expansion of Windows 8.3 aliases used by runner TEMP paths.
        for path in (self.stage,*self.stage.parents):
            if path==self.root:
                break
            if is_link(path):
                raise ValueError('Build stage paths must not contain symlinks')
        self.stage=self.stage.resolve()
        self.external = WINDOWS and self.stage.parent == windows_build_cache().resolve()
        if self.external:
            if not re.fullmatch('[0-9a-f]{16}', self.stage.name):
                raise ValueError('Invalid Windows build cache directory')
            return
        base=self.root/'local/setup/builds'
        if self.stage==base or not self.stage.is_relative_to(base):
            raise ValueError('Stage root must be a directory below local/setup/builds/')
        relative=self.stage.relative_to(base)
        if len(relative.parts)!=1 or not re.fullmatch(r'[A-Za-z0-9_-]{1,80}',relative.name):
            raise ValueError('Build job ID must contain 1-80 ASCII letters, digits, underscores or hyphens')

    def _record(self, token, key):
        record = dict(version=2, project_identity=dict(token=token), kind='kirby-native-build-stage')
        if self.external:
            if _cache_name(self.root, token, key) != self.stage.name:
                raise ValueError('Windows build cache does not belong to this installation')
            record.update(version=3, cache_key=key)
        return record

    def _read_record(self):
        marker = self.stage/'.layout.json'
        if not marker.exists() and not is_link(marker):
            return None
        if is_link(marker) or not marker.is_file() or marker.stat().st_size > 4096:
            raise ValueError('Invalid build stage ownership record')
        with os.fdopen(open_read(marker), 'r', encoding='utf-8') as stream:
            record = json.load(stream)
        if not isinstance(record, dict):
            raise ValueError('Invalid build stage ownership record')
        return record

    def owns_cache(self):
        """Check an existing cache without creating tokens or adopting a legacy layout."""
        if not self.external and not re.fullmatch('cache-[0-9a-f]{64}', self.stage.name):
            return False
        record = self._read_record()
        if record is None:
            return False
        token = _read_token(self.root)
        if record.get('project_identity') != dict(token=token):
            return False
        return record == self._record(token, record.get('cache_key'))

    def ensure(self):
        if self.stage is not None:
            self._check_stage()
            self.stage.mkdir(parents=True,exist_ok=True,mode=0o700)
            marker=self.stage/'.layout.json'
            previous = self._read_record()
            if previous is not None:
                if previous.get('version')==1:
                    info=self.root.stat()
                    legacy=dict(version=1,project_identity=dict(device=info.st_dev,inode=info.st_ino),
                                kind='kirby-native-build-stage')
                    if previous!=legacy:
                        raise ValueError('Build stage belongs to another layout or checkout')
            elif any(self.stage.iterdir()):
                raise ValueError('Refusing an unowned, nonempty build stage')
            key = self.cache_key if self.cache_key is not None else (previous or {}).get('cache_key')
            record = self._record(checkout_token(self.root), key)
            if self.external and previous is not None and previous != record:
                raise ValueError('Windows build cache ownership record mismatch')
            if previous is not None and previous.get('version')!=1 and previous!=record:
                raise ValueError('Build stage belongs to another layout or checkout')
            if previous!=record:
                import tempfile
                fd,name=tempfile.mkstemp(prefix='.layout-',dir=self.stage)
                try:
                    with os.fdopen(fd,'w',encoding='utf-8') as stream:
                        stream.write(json.dumps(record)+'\n');stream.flush();os.fsync(stream.fileno())
                    if self.external:
                        os.rename(name,marker)  # Windows refuses to overwrite a concurrent owner's marker.
                    else:
                        os.replace(name,marker)
                finally:
                    Path(name).unlink(missing_ok=True)
            for path in self.outputs:
                if is_link(path):
                    raise ValueError('Build output directories must not be symlinks')
        for path in (self.generated,self.metadata,self.logs):
            path.mkdir(parents=True,exist_ok=True,mode=0o700)
