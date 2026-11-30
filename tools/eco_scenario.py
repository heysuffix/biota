#!/usr/bin/env python3
"""Compile a versioned, integer-only landscape scenario into an Eco frame."""
import argparse
import json
from pathlib import Path
from eco_wire import frame, integer, read_bounded, unique

MAX = 10**9
U32 = 2**32 - 1
I32 = (-2**31, 2**31 - 1)
# name: (default, inclusive lower bound, inclusive upper bound)
CONFIG = dict(seed=(1, 0, 2**64-1), year_days=(360, 4, 10000),
              mean_temperature=(180, -800, 800), seasonal_amplitude=(120, 0, 800),
              rain=(300, 0, 10**6), evaporation=(100, 0, 10**6),
              ignition=(1, 0, 1000), spread=(600, 0, 1000))
SPECIES = dict(id=(0, 1, U32), layer=(0, 0, 3), capacity=(10000, 1, MAX),
               growth=(100, 0, 10**6), opacity=(500, 0, 1000), shade_tolerance=(100, 0, 1000),
               water_cost=(500, 0, 1000), nitrogen_cost=(100, 0, 1000),
               min_temperature=(0, -4000, 3999), max_temperature=(400, -3999, 4000),
               seasonal=(200, 0, 1000), senescence=(5, 0, 1000), maturity=(30, 0, U32),
               lifespan=(3600, 1, U32), seed_rate=(20, 0, 1000), dispersal=(500, 0, 1000),
               seed_decay=(5, 0, 1000), establishment=(20, 1, MAX), flammability=(600, 0, 1000),
               susceptibility=(500, 0, 1000), recovery=(50, 0, 1000),
               pioneer_affinity=(0, -1000, 1000), acclimation_limit=(0, 0, 400), acclimation_rate=(0, 0, 1000))
CELL = dict(elevation=(0, -1000, 10000), temperature_offset=(0, -800, 800), rain_factor=(1000, 0, 2000),
            permeability=(300, 0, 1000), surface_capacity=(10000, 1, MAX), groundwater_capacity=(20000, 0, MAX),
            surface=(0, 0, MAX), groundwater=(0, 0, MAX), snow=(0, 0, MAX), mineral_n=(0, 0, MAX),
            litter_c=(0, 0, MAX), litter_n=(0, 0, MAX), fire=(0, 0, 3))
COHORT = dict(species=(0, 1, U32), carbon=(0, 1, MAX), nitrogen=(0, 0, MAX), age=(0, 0, U32), infection=(0, 0, 1000))
WEATHER = dict(id=(0, 1, U32), min_x=(0, *I32), min_y=(0, *I32), max_x=(0, *I32), max_y=(0, *I32),
               first_day=(0, 0, 2**64-1), last_day=(0, 0, 2**64-1), rain_factor=(1000, 0, 4000),
               temperature_offset=(0, -800, 800), wind_x=(0, -1000, 1000), wind_y=(0, -1000, 1000),
               drift_x=(0, -16000, 16000), drift_y=(0, -16000, 16000))
SEED = dict(species=(0, 1, U32), carbon=(0, 1, MAX), nitrogen=(0, 0, MAX))


def keys(obj, allowed, required=()):
    if not isinstance(obj, dict) or set(obj)-set(allowed) or set(required)-set(obj):
        raise ValueError('unexpected or missing field')


def record(obj, schema):
    keys(obj, schema)
    return {k: integer(obj.get(k, default), lo, hi) for k, (default, lo, hi) in schema.items()}


def items(value, limit):
    if not isinstance(value, list) or len(value) > limit:
        raise ValueError('list limit')
    return value


def indexed(values, schema, limit, key):
    result = {}
    for obj in items(values, limit):
        r = record(obj, schema)
        if r[key] in result:
            raise ValueError('duplicate identifier')
        result[r[key]] = r
    return result


def grid_cells(grid, biomes):
    keys(grid, ('origin', 'stride', 'rows'), ('origin', 'stride', 'rows'))
    origin = items(grid['origin'], 2)
    if len(origin) != 2:
        raise ValueError('origin requires x,y')
    ox, oy = (integer(v, *I32) for v in origin)
    stride = integer(grid['stride'], 1, 2**31-1)
    rows = items(grid['rows'], 65536)
    width = None
    count = 0
    for y, row in enumerate(rows):
        row = items(row, 65536)
        width = len(row) if width is None else width
        if not width or len(row) != width or (y+1)*width > 65536:
            raise ValueError('rectangular terrain limit')
        for x, entry in enumerate(row):
            if entry is None:
                continue
            keys(entry, ('biome', 'elevation'), ('biome', 'elevation'))
            biome = entry['biome']
            if not isinstance(biome, str) or biome not in biomes:
                raise ValueError('unknown biome')
            count += 1
            yield dict(x=integer(ox+x*stride, *I32), y=integer(oy+y*stride, *I32),
                       biome=biome, terrain={'elevation': entry['elevation']})
    if not count:
        raise ValueError('empty grid')


def compile_scenario(doc):
    keys(doc, ('version', 'config', 'species', 'biomes', 'cells', 'grid', 'weather'), ('version', 'species'))
    schema_version = integer(doc['version'], 1, 2)
    if schema_version == 1 and 'weather' in doc:
        raise ValueError('weather requires schema version 2')
    weather = indexed(doc.get('weather', []), WEATHER, 1024, 'id')
    for r in weather.values():
        if r['min_x'] > r['max_x'] or r['min_y'] > r['max_y'] or r['first_day'] > r['last_day']:
            raise ValueError('invalid weather region')
        span = r['last_day']-r['first_day']
        for axis in ('x', 'y'):
            velocity = r['drift_'+axis]
            if velocity:
                room = I32[1]-r['max_'+axis] if velocity > 0 else r['min_'+axis]-I32[0]
                if span > (room*1000+999)//abs(velocity):
                    raise ValueError('weather drift exceeds coordinate range')
    cfg = record(doc.get('config', {}), CONFIG)
    species = indexed(doc['species'], SPECIES, 64, 'id')
    for s in species.values():
        if s['min_temperature'] >= s['max_temperature'] or s['maturity'] >= s['lifespan'] or s['establishment'] > s['capacity']:
            raise ValueError('invalid species lifecycle or temperature')
    raw_biomes = doc.get('biomes', {})
    if not isinstance(raw_biomes, dict) or len(raw_biomes) > 256:
        raise ValueError('biome limit')
    biomes = {k: record(v, CELL) for k, v in raw_biomes.items()}
    if any(not k or len(k) > 64 for k in biomes):
        raise ValueError('biome name limit')
    cells = {}
    entries = items(doc.get('cells', []), 65536)
    if 'grid' in doc:
        entries = entries + list(grid_cells(doc['grid'], biomes))
    if not 1 <= len(entries) <= 65536:
        raise ValueError('cell limit')
    for entry in entries:
        keys(entry, ('x', 'y', 'biome', 'terrain', 'cohorts', 'seeds'), ('x', 'y'))
        p = (integer(entry['y'], *I32), integer(entry['x'], *I32))
        if p in cells:
            raise ValueError('duplicate cell')
        base = {}
        if 'biome' in entry:
            name = entry['biome']
            if not isinstance(name, str) or name not in biomes:
                raise ValueError('unknown biome')
            base = biomes[name]
        override = entry.get('terrain', {})
        keys(override, CELL)
        cell = record({**base, **override}, CELL)
        if cell['surface'] > cell['surface_capacity'] or cell['groundwater'] > cell['groundwater_capacity']:
            raise ValueError('water capacity')
        cohort_schema = dict(COHORT, thermal_offset=(0, -400, 400)) if schema_version == 2 else COHORT
        cohorts = indexed(entry.get('cohorts', []), cohort_schema, 32, 'species')
        seeds = indexed(entry.get('seeds', []), SEED, 64, 'species')
        for ident, c in cohorts.items():
            if ident not in species or c['carbon'] > species[ident]['capacity'] or c['age'] > species[ident]['lifespan']:
                raise ValueError('invalid cohort')
            if abs(c.get('thermal_offset', 0)) > species[ident]['acclimation_limit']:
                raise ValueError('cohort acclimation limit')
        if set(seeds)-set(species):
            raise ValueError('unknown seed species')
        stocks = list(cohorts.values()) + list(seeds.values())
        if cell['litter_c']+sum(c['carbon'] for c in stocks) > MAX or cell['mineral_n']+cell['litter_n']+sum(c['nitrogen'] for c in stocks) > MAX:
            raise ValueError('cell element limit')
        cells[p] = cell, cohorts, seeds
    extended = any(any(s[k] for k in ('pioneer_affinity', 'acclimation_limit', 'acclimation_rate')) for s in species.values())
    extended = extended or any(c.get('thermal_offset', 0) for _, cohorts, _ in cells.values() for c in cohorts.values())
    drifting = any(r['drift_x'] or r['drift_y'] for r in weather.values())
    version = 4 if drifting else 3 if extended else 2 if weather else 1
    def line(values):
        return ' '.join(map(str, values))
    out = [f'ECO-LAND {version}', line([0, *cfg.values()])]
    if version >= 2:
        out.append(str(len(weather)))
        for _, r in sorted(weather.items()):
            out.append(line(list(r.values())[:13 if version >= 4 else 11]))
    out.append(str(len(species)))
    for _, s in sorted(species.items()):
        out.append(line(list(s.values())[:24 if version >= 3 else 21]))
    out.append(str(len(cells)))
    for (y, x), (cell, cohorts, seeds) in sorted(cells.items()):
        out.append(line([x, y, *cell.values(), len(cohorts), len(seeds), *([0, 0] if version >= 3 else [])]))
        for _, c in sorted(cohorts.items()):
            out.append(line([*[c[k] for k in COHORT], *([c.get('thermal_offset', 0)] if version >= 3 else [])]))
        for _, s in sorted(seeds.items()):
            out.append(line(s.values()))
    return ('\n'.join(out + ['END', ''])).encode('ascii')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path)
    p.add_argument('destination', type=Path)
    p.add_argument('--raw', action='store_true', help='emit canonical checkpoint text instead of frame')
    args = p.parse_args()
    try:
        doc = json.loads(read_bounded(args.source, 32*1024*1024), object_pairs_hook=unique)
        data = compile_scenario(doc)
        with args.destination.open('xb') as f:
            f.write(data if args.raw else frame(1, data))
    except (ValueError, OSError, RecursionError) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
