#!/usr/bin/env python3
"""Inspect or prune unreferenced local Atlas generations during offline maintenance."""
import argparse
import json
import re
import shutil
import sqlite3
from pathlib import Path
from eco_atlas_authority import CatalogAuthority, sync_directory


def maintain(root, keep=2, apply=False):
    if type(keep) is not int or not 0 <= keep <= 1000:
        raise ValueError('retention limit')
    root = Path(root).resolve()
    if not (root/'authority.sqlite').is_file():
        raise ValueError('authority database required')
    with CatalogAuthority(root) as authority:
        authority.db.execute('BEGIN IMMEDIATE')
        try:
            seq, active, _, _ = authority.manifest()
            name = active.parent.name
            candidates = []
            for p in authority.catalogs.iterdir():
                if p.name == name or p.is_symlink() or not p.is_dir() or not re.fullmatch(r'g-[0-9a-f]{32}', p.name):
                    continue
                candidates.append(p)
            candidates.sort(key=lambda p: (p.stat().st_mtime_ns, p.name), reverse=True)
            protected = candidates[:keep]
            remove = candidates[keep:]
            if apply:
                for p in remove:
                    # Never follow a directory symlink; shutil.rmtree rejects top-level symlinks.
                    if p.is_symlink() or p.parent != authority.catalogs or p.name == name:
                        raise ValueError('unsafe generation')
                    shutil.rmtree(p)
                sync_directory(authority.catalogs)
            authority.db.execute('COMMIT')
            return {'active_sequence': seq, 'active': name, 'retained': [p.name for p in protected],
                    'candidates': [p.name for p in remove], 'applied': apply}
        except BaseException:
            if authority.db.in_transaction:
                authority.db.execute('ROLLBACK')
            raise


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('root', type=Path)
    p.add_argument('--keep', type=int, default=2)
    p.add_argument('--apply-offline', action='store_true', help='delete candidates only after all authority processes have stopped')
    a = p.parse_args()
    try:
        print(json.dumps(maintain(a.root, a.keep, a.apply_offline), sort_keys=True))
    except (ValueError, OSError, sqlite3.Error) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
