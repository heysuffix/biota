#!/usr/bin/env python3
"""Construct a resident or streamed coupled scenario with the native validator."""
import argparse
import json
from pathlib import Path
from eco_coupled import Simulation, Species, Strain, Animal, Water, assign, point
from eco_scenario import compile_scenario, keys, items
from eco_wire import frame, integer, read_bounded, unique
from eco_host import NativeError

U32 = 2**32-1


def validate(doc):
    keys(doc, ('version', 'landscape', 'population_capacity', 'species', 'strains', 'animals', 'water',
               'links', 'ports', 'barriers', 'routes'), ('version', 'landscape'))
    integer(doc['version'], 1, 1)
    land = frame(1, compile_scenario(doc['landscape']))
    capacity = integer(doc.get('population_capacity', 4096), 1, 1000000)
    registries = {}
    for key, kind, limit in [('species', Species, 256), ('strains', Strain, 16)]:
        seen = set()
        rows = items(doc.get(key, []), limit)
        for row in rows:
            assign(kind(), row)
            ident = integer(row.get('id', 0), 1, U32)
            if ident in seen:
                raise ValueError('duplicate registry id')
            seen.add(ident)
        registries[key] = seen
    animals = items(doc.get('animals', []), capacity)
    for row in animals:
        keys(row, ('animal', 'infections'), ('animal',))
        a = row['animal']
        assign(Animal(), a, ('mother', 'father'))
        if a.get('species') not in registries['species']:
            raise ValueError('unregistered animal species')
        ids = [integer(n, 1, U32) for n in items(row.get('infections', []), 16)]
        if len(set(ids)) != len(ids) or set(ids)-registries['strains']:
            raise ValueError('invalid infections')
    bodies = set()
    for row in items(doc.get('water', []), 65536):
        keys(row, ('id', 'body'), ('id', 'body'))
        ident = integer(row['id'], 1, U32)
        if ident in bodies:
            raise ValueError('duplicate water id')
        bodies.add(ident)
        assign(Water(), row['body'])
    for row in items(doc.get('links', []), 65536):
        keys(row, ('source', 'target', 'fraction'), ('source', 'target', 'fraction'))
        if integer(row['source'], 1, U32) not in bodies or integer(row['target'], 1, U32) not in bodies:
            raise ValueError('unknown water link')
        integer(row['fraction'], 1, 1000)
    for row in items(doc.get('ports', []), 65536):
        keys(row, ('cell', 'body', 'fraction'), ('cell', 'body', 'fraction'))
        point(row['cell'])
        if integer(row['body'], 1, U32) not in bodies:
            raise ValueError('unknown port body')
        integer(row['fraction'], 1, 1000)
    for row in items(doc.get('barriers', []), 65536):
        keys(row, ('cell', 'cost'), ('cell', 'cost'))
        point(row['cell']);integer(row['cost'], 0, 1000)
    for row in items(doc.get('routes', []), 256):
        keys(row, ('species', 'summer', 'winter'), ('species', 'summer', 'winter'))
        if integer(row['species'], 1, U32) not in registries['species']:
            raise ValueError('unknown route species')
        point(row['summer']);point(row['winter'])
    return land, capacity


def compile_system(library, doc, scratch=None):
    checkpoint, capacity = validate(doc)
    world = Simulation.from_land(library, checkpoint, capacity, scratch)
    try:
        for row in sorted(doc.get('species', []), key=lambda x: x['id']):
            world.register_species(row)
        for row in sorted(doc.get('strains', []), key=lambda x: x['id']):
            world.register_strain(row)
        # Animal array order is semantic: it establishes stable initial handle slots.
        for row in doc.get('animals', []):
            ident = world.spawn(row['animal'])
            for strain in sorted(row.get('infections', [])):
                world.infect(ident, strain)
        for row in sorted(doc.get('water', []), key=lambda x: x['id']):
            world.add_water(row['id'], row['body'])
        for row in doc.get('links', []):
            world.connect_water(row['source'], row['target'], row['fraction'])
        for row in doc.get('ports', []):
            world.water_port(row['cell'], row['body'], row['fraction'])
        for row in doc.get('barriers', []):
            world.barrier(row['cell'], row['cost'])
        for row in doc.get('routes', []):
            world.route(row['species'], row['summer'], row['winter'])
        return world
    except BaseException:
        world.close()
        raise


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('library')
    p.add_argument('scenario', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--scratch', type=Path, help='existing directory; output becomes an Atlas catalog')
    args = p.parse_args()
    try:
        if args.output.exists() or args.output.resolve() == args.scenario.resolve():
            raise ValueError('output must not exist')
        doc = json.loads(read_bounded(args.scenario, 32*1024*1024), object_pairs_hook=unique)
        with compile_system(args.library, doc, args.scratch) as world:
            if args.scratch:
                world.save_catalog(args.output)
            else:
                # Exclusive create rather than replacing another author's world.
                with args.output.open('xb') as stream:
                    stream.write(world.save())
            print(json.dumps(world.info(), sort_keys=True))
    except (ValueError, OSError, NativeError, RecursionError) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
