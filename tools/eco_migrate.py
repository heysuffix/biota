#!/usr/bin/env python3
"""Validate and migrate scenario JSON or legacy native checkpoint text."""
import argparse
import json
from pathlib import Path
from eco_scenario import compile_scenario
from eco_wire import frame, unframe, read_bounded, unique, MAX_PAYLOAD
from eco_host import Landscape, NativeError
from eco_coupled import Simulation


def migrate_scenario(doc):
    before = compile_scenario(doc)
    result = dict(doc, version=2)
    if compile_scenario(result) != before:
        raise ValueError('migration changed initial world')
    return result


def migrate_checkpoint(library, kind, raw):
    ident = 1 if kind == 'landscape' else 2
    framed = frame(ident, raw)
    if kind == 'landscape':
        with Landscape(library, framed) as world:
            output = world.snapshot()
    elif kind == 'ecosystem':
        with Simulation.load(library, framed) as world:
            output = world.save()
    else:
        raise ValueError('unsupported checkpoint kind')
    if unframe(output, ident) != raw:
        raise ValueError('legacy payload changed during canonical round trip')
    return output


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('kind', choices=['scenario', 'landscape', 'ecosystem'])
    p.add_argument('source', type=Path)
    p.add_argument('destination', type=Path)
    p.add_argument('--library')
    args = p.parse_args()
    try:
        if args.kind == 'scenario':
            result = migrate_scenario(json.loads(read_bounded(args.source, 32*1024*1024), object_pairs_hook=unique))
            data = (json.dumps(result, indent=2, sort_keys=True, allow_nan=False)+'\n').encode('utf-8')
        else:
            if not args.library:
                raise ValueError('native library is required to validate the legacy checkpoint')
            data = migrate_checkpoint(args.library, args.kind, read_bounded(args.source, MAX_PAYLOAD))
        with args.destination.open('xb') as stream:
            stream.write(data)
    except (ValueError, OSError, NativeError, RecursionError) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
