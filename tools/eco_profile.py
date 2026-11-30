#!/usr/bin/env python3
"""Measure a real native workload and compare it with a compatible baseline."""
import argparse
import hashlib
import json
import platform
import statistics
import time
from pathlib import Path
from eco_coupled import Simulation, NativeError
from eco_system_scenario import compile_system
from eco_wire import read_bounded, unique, integer
from eco_host import atomic_replace


def measure(library, scenario, days, runs, workers):
    doc = json.loads(scenario, object_pairs_hook=unique)
    days = integer(days, 1, 365)
    runs = integer(runs, 1, 9)
    workers = integer(workers, 1, 64)
    results = []
    reference = None
    for w in sorted({1, workers}):
        samples = []
        for _ in range(runs):
            with compile_system(library, doc) as sim:
                start = sim.clock()
                if days*(start['cells']+doc.get('population_capacity', 4096))*runs*len({1, workers}) > 16777216:
                    raise ValueError('profile workload budget')
                before = time.perf_counter_ns()
                for _ in range(days):
                    sim.step(w)
                elapsed = time.perf_counter_ns()-before
                after = sim.clock()
                if after['day'] != start['day']+days:
                    raise RuntimeError('day mismatch')
                fingerprint = hashlib.sha256(sim.save()).hexdigest()
                if reference is None:
                    reference = fingerprint
                if reference != fingerprint:
                    raise RuntimeError('deterministic replay mismatch')
                samples.append(elapsed)
        results.append({'workers': w, 'samples_ns': samples, 'median_ns': statistics.median(samples)})
    return {'version': 1, 'platform': platform.platform(), 'architecture': platform.machine(),
            'processor': platform.processor(), 'scenario_sha256': hashlib.sha256(scenario).hexdigest(),
            'days': days, 'runs': runs, 'final_sha256': reference, 'measurements': results}


def compare(current, baseline, tolerance):
    tolerance = integer(tolerance, 0, 1000)
    for k in ('version', 'platform', 'architecture', 'processor', 'scenario_sha256', 'days', 'runs'):
        if current[k] != baseline.get(k):
            raise ValueError('incompatible baseline: '+k)
    if current['final_sha256'] != baseline.get('final_sha256'):
        raise ValueError('baseline trajectory differs')
    old = {r['workers']: r['median_ns'] for r in baseline['measurements']}
    new = {r['workers']: r['median_ns'] for r in current['measurements']}
    if set(old) != set(new):
        raise ValueError('baseline worker configurations differ')
    failures = []
    for workers in sorted(new):
        a, b = old[workers], new[workers]
        if type(a) not in (int, float) or type(b) not in (int, float) or not 0 < a < float('inf') or not 0 < b < float('inf'):
            raise ValueError('invalid timing data')
        if b*1000 > a*(1000+tolerance):
            failures.append({'workers': workers, 'baseline_ns': a, 'current_ns': b})
    return failures


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('library')
    p.add_argument('scenario', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--days', type=int, default=10)
    p.add_argument('--runs', type=int, default=3)
    p.add_argument('--workers', type=int, default=4)
    p.add_argument('--baseline', type=Path)
    p.add_argument('--tolerance-permille', type=int, default=150)
    args = p.parse_args()
    try:
        if args.output.resolve() in {args.scenario.resolve(), args.baseline.resolve() if args.baseline else None}:
            raise ValueError('output must be separate from input and baseline')
        report = measure(args.library, read_bounded(args.scenario, 32*1024*1024), args.days, args.runs, args.workers)
        report['regressions'] = None
        if args.baseline:
            old = json.loads(read_bounded(args.baseline, 1024*1024), object_pairs_hook=unique)
            report['regressions'] = compare(report, old, args.tolerance_permille)
            report['tolerance_permille'] = args.tolerance_permille
        atomic_replace(args.output, (json.dumps(report, sort_keys=True, indent=2, allow_nan=False)+'\n').encode())
        return 1 if report['regressions'] else 0
    except (ValueError, OSError, NativeError, RuntimeError, KeyError, TypeError) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    raise SystemExit(main())
