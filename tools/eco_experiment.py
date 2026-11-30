#!/usr/bin/env python3
"""Paired seeded landscape experiments and native workload measurements."""
import argparse
import copy
import hashlib
import json
import statistics
import time
from pathlib import Path
from eco_scenario import compile_scenario, integer, keys, items, CONFIG
from eco_host import Landscape, NativeError, atomic_replace
from eco_wire import frame, read_bounded, unique

METRICS = ('water', 'carbon', 'nitrogen')


def prepare(plan):
    keys(plan, ('version', 'scenario', 'seeds', 'days', 'workers', 'treatment'),
         ('version', 'scenario', 'seeds', 'days', 'treatment'))
    integer(plan['version'], 1, 1)
    seeds = [integer(s, 0, 2**64-1) for s in items(plan['seeds'], 64)]
    if not seeds or len(seeds) != len(set(seeds)):
        raise ValueError('empty or duplicate seeds')
    days = integer(plan['days'], 1, 4096)
    workers = integer(plan.get('workers', 1), 1, 64)
    treatment = plan['treatment']
    keys(treatment, set(CONFIG)-{'seed'})
    if not treatment:
        raise ValueError('empty treatment')
    base = copy.deepcopy(plan['scenario'])
    compile_scenario(base)
    base.setdefault('config', {})
    candidate = copy.deepcopy(base)
    candidate['config'].update(treatment)
    compile_scenario(candidate)
    def jobs():
        for seed in seeds:
            a = dict(base, config=dict(base['config'], seed=seed))
            b = dict(candidate, config=dict(candidate['config'], seed=seed))
            yield seed, a, b
    return days, workers, jobs()


def summarize(rows):
    if not rows:
        raise ValueError('empty results')
    result = {}
    for k in METRICS:
        d = [row['treatment'][k]-row['control'][k] for row in rows]
        result[k] = {'mean_difference': statistics.mean(d), 'median_difference': statistics.median(d),
                     'minimum_difference': min(d), 'maximum_difference': max(d),
                     'sample_stdev': statistics.stdev(d) if len(d) > 1 else None}
    return result


def run(library, plan):
    days, workers, jobs = prepare(plan)
    rows = []
    total_cell_days = 0
    for seed, a, b in jobs:
        row = {'seed': seed}
        for name, doc in (('control', a), ('treatment', b)):
            checkpoint = frame(1, compile_scenario(doc))
            with Landscape(library, checkpoint) as land:
                count = land.info()['cell_count']
                work = count * days
                if total_cell_days + work > 16777216:
                    raise ValueError('experiment cell-day budget')
                total_cell_days += work
                start = time.perf_counter_ns()
                for _ in range(days):
                    land.step(workers)
                elapsed = time.perf_counter_ns()-start
                info = land.info()
                info.update(checkpoint_sha256=hashlib.sha256(land.snapshot()).hexdigest(),
                            elapsed_ns=elapsed, cell_days=work,
                            cell_days_per_second=work*1e9/elapsed if elapsed else None)
                row[name] = info
        rows.append(row)
    return {'version': 1, 'days': days, 'workers': workers, 'paired_runs': len(rows),
            'total_cell_days': total_cell_days, 'runs': rows, 'effects': summarize(rows),
            'interpretation': 'Descriptive paired game-model results; not scientific calibration.'}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('library')
    p.add_argument('plan')
    p.add_argument('output')
    args = p.parse_args()
    try:
        if Path(args.plan).resolve() == Path(args.output).resolve():
            raise ValueError('use a separate output')
        plan = json.loads(read_bounded(args.plan, 32*1024*1024), object_pairs_hook=unique)
        result = run(args.library, plan)
        result['plan_sha256'] = hashlib.sha256(json.dumps(plan, sort_keys=True, separators=(',', ':')).encode()).hexdigest()
        atomic_replace(args.output, (json.dumps(result, sort_keys=True, indent=2, allow_nan=False)+'\n').encode())
    except (ValueError, OSError, NativeError, RecursionError) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
