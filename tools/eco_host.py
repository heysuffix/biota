#!/usr/bin/env python3
"""Single-owner headless Landscape client and bounded region change sampling."""
import argparse
import ctypes as C
import json
import os
import tempfile
from collections import deque
from pathlib import Path
from eco_wire import HEADER, MAX_PAYLOAD, read_bounded, digest, unframe

U64, U32, I32 = C.c_uint64, C.c_uint32, C.c_int32
CELL_LIMIT = 65536


class Info(C.Structure):
    _fields_ = [(k, U64) for k in ('revision', 'day', 'cell_count', 'water', 'carbon', 'nitrogen')]


class Cell(C.Structure):
    _fields_ = ([(k, I32) for k in ('x', 'y', 'elevation', 'temperature_offset')]
                + [(k, U32) for k in ('rain_factor', 'permeability', 'fire', 'fire_count')]
                + [(k, U64) for k in ('surface_capacity', 'groundwater_capacity', 'surface', 'groundwater',
                                      'snow', 'mineral_n', 'litter_c', 'litter_n', 'last_burn')]
                + [(k, U32) for k in ('cohort_count', 'seed_count')])


def view(obj):
    return {name: getattr(obj, name) for name, _ in obj._fields_}


class NativeError(RuntimeError):
    pass


class Landscape:
    def __init__(self, library, checkpoint):
        if not isinstance(checkpoint, bytes) or len(checkpoint) > MAX_PAYLOAD + HEADER.size:
            raise ValueError('checkpoint byte limit')
        self.lib = C.CDLL(str(Path(library).resolve()))
        ptr = C.c_void_p
        signatures = {'abi': (U32, []), 'error': (C.c_char_p, []), 'destroy': (None, [ptr]),
                      'load': (I32, [ptr, U64, C.POINTER(ptr)]),
                      'get_info': (I32, [ptr, C.POINTER(Info)]),
                      'get_clock': (I32, [ptr, C.POINTER(U64), C.POINTER(U64), C.POINTER(U64)]),
                      'step': (I32, [ptr, U64, U32]), 'replay': (I32, [ptr, U64, ptr, U64, U32]),
                      'save': (I32, [ptr, U64, ptr, U64, C.POINTER(U64)]),
                      'read_cells': (I32, [ptr, U64, U64, C.POINTER(Cell), U64, C.POINTER(U64)])}
        for name, (result, args) in signatures.items():
            f = getattr(self.lib, 'eco_land_' + name)
            f.restype, f.argtypes = result, args
        if self.lib.eco_land_abi() != 1:
            raise NativeError('unsupported landscape ABI')
        self.handle = ptr()
        data = C.create_string_buffer(checkpoint)
        self._check(self.lib.eco_land_load(data, len(checkpoint), C.byref(self.handle)))

    def _check(self, status):
        if status:
            raise NativeError(f'{status}: {self.lib.eco_land_error().decode("utf-8", "replace")}')

    def _open(self):
        if not self.handle:
            raise NativeError('closed landscape')
        return self.handle

    def close(self):
        if self.handle:
            self.lib.eco_land_destroy(self.handle)
            self.handle = C.c_void_p()

    def __enter__(self):
        self._open()
        return self

    def __exit__(self, *_):
        self.close()

    def info(self):
        result = Info()
        self._check(self.lib.eco_land_get_info(self._open(), C.byref(result)))
        return view(result)

    def clock(self):
        rev, day, count = U64(), U64(), U64()
        self._check(self.lib.eco_land_get_clock(self._open(), C.byref(rev), C.byref(day), C.byref(count)))
        return {'revision': rev.value, 'day': day.value, 'cell_count': count.value}

    @staticmethod
    def workers(value):
        if type(value) is not int or not 1 <= value <= 64:
            raise ValueError('worker limit')
        return value

    def step(self, workers=1):
        self._check(self.lib.eco_land_step(self._open(), self.clock()['revision'], self.workers(workers)))

    def replay(self, journal, workers=1):
        if not isinstance(journal, bytes) or len(journal) > 4*1024*1024 + HEADER.size:
            raise ValueError('journal byte limit')
        data = C.create_string_buffer(journal)
        self._check(self.lib.eco_land_replay(self._open(), self.clock()['revision'], data, len(journal), self.workers(workers)))

    def snapshot(self):
        rev = self.clock()['revision']
        size = U64()
        self._check(self.lib.eco_land_save(self._open(), rev, None, 0, C.byref(size)))
        if not HEADER.size <= size.value <= MAX_PAYLOAD + HEADER.size:
            raise NativeError('native snapshot limit')
        data = C.create_string_buffer(size.value)
        self._check(self.lib.eco_land_save(self._open(), rev, data, len(data), C.byref(size)))
        if size.value != len(data):
            raise NativeError('snapshot size changed')
        return data.raw

    def pages(self, page_size=256):
        if type(page_size) is not int or not 1 <= page_size <= CELL_LIMIT:
            raise ValueError('page size')
        info = self.clock()
        if info['cell_count'] > CELL_LIMIT:
            raise NativeError('native cell limit')
        buf = (Cell * page_size)()
        for offset in range(0, info['cell_count'], page_size):
            count = U64()
            self._check(self.lib.eco_land_read_cells(self._open(), info['revision'], offset, buf, page_size, C.byref(count)))
            if count.value != min(page_size, info['cell_count']-offset):
                raise NativeError('unexpected page length')
            yield [view(buf[i]) for i in range(count.value)]


class Subscription:
    """Sample cell summaries, not a lossless per-command event log."""
    FIELDS = frozenset(name for name, _ in Cell._fields_) - {'x', 'y'}

    def __init__(self, bounds, fields, capacity=64, max_cells=4096):
        if len(bounds) != 4 or any(type(v) is not int or not -2**31 <= v < 2**31 for v in bounds):
            raise ValueError('invalid bounds')
        if bounds[0] > bounds[2] or bounds[1] > bounds[3]:
            raise ValueError('inverted bounds')
        if type(capacity) is not int or type(max_cells) is not int or not 1 <= capacity <= 1024 or not 1 <= max_cells <= CELL_LIMIT:
            raise ValueError('subscription limit')
        self.fields = tuple(sorted(set(fields)))
        if not self.fields or not set(self.fields) <= self.FIELDS:
            raise ValueError('unknown field')
        self.bounds, self.capacity, self.max_cells = tuple(bounds), capacity, max_cells
        self.pending = deque()
        self.previous = {}
        self.revision = None
        self.lost = 0

    def sample(self, revision, pages):
        if type(revision) is not int or revision < 0 or self.revision is not None and revision < self.revision:
            raise ValueError('revision regression')
        x0, y0, x1, y1 = self.bounds
        next_cells = {}
        for page in pages:
            for c in page:
                x, y = c['x'], c['y']
                if x0 <= x <= x1 and y0 <= y <= y1:
                    p = (y, x)
                    if p in next_cells or len(next_cells) >= self.max_cells:
                        raise ValueError('region cell limit or duplicate')
                    next_cells[p] = tuple(c[k] for k in self.fields)
        if revision == self.revision:
            if next_cells != self.previous:
                raise ValueError('changed state at same revision')
            return
        for y, x in sorted(set(self.previous) | set(next_cells)):
            old, new = self.previous.get((y, x)), next_cells.get((y, x))
            if old == new:
                continue
            event = {'revision': revision, 'x': x, 'y': y,
                     'kind': 'removed' if new is None else 'changed' if old is not None else 'added',
                     'values': None if new is None else dict(zip(self.fields, new))}
            if len(self.pending) == self.capacity:
                self.pending.popleft()
                self.lost += 1
            self.pending.append(event)
        self.previous, self.revision = next_cells, revision

    def drain(self):
        result = {'lost': self.lost, 'revision': self.revision, 'events': list(self.pending)}
        self.pending.clear()
        self.lost = 0
        return result

    def baseline(self):
        return {'revision': self.revision, 'cells': [dict(x=x, y=y, **dict(zip(self.fields, values)))
                for (y, x), values in sorted(self.previous.items())]}


def atomic_replace(path, data):
    """Same-directory replacement with file fsync; directory fsync on POSIX."""
    path = Path(path)
    fd, name = tempfile.mkstemp(prefix='.'+path.name+'.', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(name, path)
        if os.name == 'posix':
            directory = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(directory)
            finally:
                os.close(directory)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('library')
    p.add_argument('checkpoint')
    p.add_argument('--journal')
    p.add_argument('--days', type=int, default=0)
    p.add_argument('--workers', type=int, default=1)
    p.add_argument('--output')
    args = p.parse_args()
    try:
        if not 0 <= args.days <= 4096 or (args.days or args.journal) and not args.output:
            raise ValueError('day limit or missing output')
        if args.output and Path(args.output).resolve() == Path(args.checkpoint).resolve():
            raise ValueError('use a separate output checkpoint')
        with Landscape(args.library, read_bounded(args.checkpoint, MAX_PAYLOAD+HEADER.size)) as land:
            if args.days * land.info()['cell_count'] > 16777216:
                raise ValueError('cell-day budget')
            if args.journal:
                land.replay(read_bounded(args.journal, 4*1024*1024+HEADER.size), args.workers)
            for _ in range(args.days):
                land.step(args.workers)
            snap = land.snapshot()
            if args.output:
                atomic_replace(args.output, snap)
            print(json.dumps(dict(land.info(), digest=digest(unframe(snap, 1))), sort_keys=True))
    except (ValueError, OSError, NativeError) as exc:
        p.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
