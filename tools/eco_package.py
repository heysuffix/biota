#!/usr/bin/env python3
"""Create and verify a deterministic ZIP of an installed Eco tree."""
import argparse
import hashlib
import json
import re
import stat
import zipfile
from eco_wire import unique
from pathlib import Path, PurePosixPath

MANIFEST = 'ECO-MANIFEST.json'
MAX_FILES = 100000
MAX_TOTAL = 4*1024**3
MAX_MANIFEST = 16*1024**2
STAMP = (1980, 1, 1, 0, 0, 0)


def safe_name(name):
    if not isinstance(name, str) or not name or any(c in name for c in '\\:<>"|?*\0') or any(ord(c) < 32 for c in name):
        raise ValueError('invalid archive path')
    p = PurePosixPath(name)
    if not p.parts or p.is_absolute() or name != p.as_posix() or any(part in ('.', '..', '') or part.endswith(('.', ' ')) for part in p.parts):
        raise ValueError('invalid archive path')
    if any(re.match(r'(?i)^(con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\.|$)', part) for part in p.parts):
        raise ValueError('reserved path')
    return name


def files(root):
    entries = []
    names = {MANIFEST.casefold()}
    total = 0
    for p in sorted(root.rglob('*')):
        if p.is_symlink():
            raise ValueError('symlinks are not accepted in release packages')
        if p.is_dir():
            continue
        if not p.is_file():
            raise ValueError('nonregular package entry')
        name = safe_name(p.relative_to(root).as_posix())
        if name.casefold() in names:
            raise ValueError('duplicate or reserved package path')
        names.add(name.casefold())
        size = p.stat().st_size
        total += size
        if len(entries) >= MAX_FILES or total > MAX_TOTAL:
            raise ValueError('package size limit')
        entries.append((name, p, size))
    if not entries:
        raise ValueError('empty package')
    return sorted(entries)


def info(name, executable=False):
    result = zipfile.ZipInfo(name, STAMP)
    result.create_system = 3
    result.external_attr = (stat.S_IFREG | (0o755 if executable else 0o644)) << 16
    result.compress_type = zipfile.ZIP_DEFLATED
    return result


def stream_hash(source, target=None, limit=MAX_TOTAL):
    h = hashlib.sha256()
    size = 0
    while True:
        data = source.read(1024*1024)
        if not data:
            break
        size += len(data)
        if size > limit:
            raise ValueError('package entry size changed')
        h.update(data)
        if target is not None:
            target.write(data)
    return size, h.hexdigest()


def build(root, output, revision):
    root, output = Path(root).resolve(), Path(output).resolve()
    if not root.is_dir() or output == root or root in output.parents:
        raise ValueError('output must be outside installed tree')
    if not re.fullmatch(r'[0-9a-f]{40}', revision):
        raise ValueError('full git commit required')
    entries = files(root)
    records = []
    created = False
    try:
        with output.open('xb') as raw:
            created = True
            with zipfile.ZipFile(raw, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9, allowZip64=True) as z:
                for name, path, expected in entries:
                    mode = bool(path.stat().st_mode & stat.S_IXUSR)
                    with path.open('rb') as src, z.open(info(name, mode), 'w', force_zip64=True) as dst:
                        size, sha = stream_hash(src, dst, expected)
                    if size != expected:
                        raise ValueError('package source changed')
                    records.append({'path': name, 'size': size, 'sha256': sha})
                manifest = json.dumps({'version': 1, 'revision': revision, 'files': records},
                                      separators=(',', ':'), sort_keys=True).encode('utf-8')+b'\n'
                if len(manifest) > MAX_MANIFEST:
                    raise ValueError('manifest size limit')
                z.writestr(info(MANIFEST), manifest)
        verify(output)
    except BaseException:
        if created:
            output.unlink(missing_ok=True)
        raise


def verify(path):
    with zipfile.ZipFile(path) as z:
        entries = z.infolist()
        if len(entries) > MAX_FILES+1 or sum(i.file_size for i in entries) > MAX_TOTAL+MAX_MANIFEST:
            raise ValueError('package size limit')
        names = {}
        for item in entries:
            name = safe_name(item.filename)
            if item.is_dir() or name.casefold() in names or stat.S_IFMT(item.external_attr >> 16) != stat.S_IFREG:
                raise ValueError('duplicate or nonregular package entry')
            names[name.casefold()] = item
        manifest = names.pop(MANIFEST.casefold(), None)
        if manifest is None or manifest.filename != MANIFEST or manifest.file_size > MAX_MANIFEST:
            raise ValueError('missing or oversized manifest')
        doc = json.loads(z.read(manifest), object_pairs_hook=unique)
        if not isinstance(doc, dict) or set(doc) != {'version', 'revision', 'files'} or type(doc['version']) is not int or doc['version'] != 1 or not isinstance(doc['revision'], str) or not re.fullmatch(r'[0-9a-f]{40}', doc['revision']):
            raise ValueError('manifest header')
        rows = doc['files']
        if not isinstance(rows, list) or not rows or len(rows) != len(names):
            raise ValueError('manifest count')
        for row in rows:
            if not isinstance(row, dict) or set(row) != {'path', 'size', 'sha256'}:
                raise ValueError('manifest row')
            name = safe_name(row['path'])
            item = names.pop(name.casefold(), None)
            if item is None or item.filename != name or type(row['size']) is not int or row['size'] != item.file_size:
                raise ValueError('manifest mismatch')
            with z.open(item) as src:
                size, sha = stream_hash(src, limit=item.file_size)
            if size != row['size'] or sha != row['sha256']:
                raise ValueError('package checksum mismatch')
        if names:
            raise ValueError('unlisted package entries')
        return doc


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest='command', required=True)
    a = sub.add_parser('build');a.add_argument('root');a.add_argument('output');a.add_argument('--revision', required=True)
    a = sub.add_parser('verify');a.add_argument('archive')
    args = p.parse_args()
    try:
        if args.command == 'build':
            build(args.root, args.output, args.revision)
        else:
            print(json.dumps(verify(args.archive), sort_keys=True))
    except (ValueError, OSError, zipfile.BadZipFile, RuntimeError) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
