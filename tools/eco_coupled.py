#!/usr/bin/env python3
"""ctypes client for resident Ecosystem and disk-backed CoupledAtlas."""
import ctypes as C
from pathlib import Path
from eco_host import Cell, NativeError
from eco_wire import HEADER, MAX_PAYLOAD, MAX_JOURNAL, integer

U16, U32, U64, I32, I64 = C.c_uint16, C.c_uint32, C.c_uint64, C.c_int32, C.c_int64
PTR = C.c_void_p
FRAME_LIMIT = MAX_PAYLOAD + HEADER.size
JOURNAL_LIMIT = MAX_JOURNAL + HEADER.size


def structure(name, fields):
    return type(name, (C.Structure,), {'_fields_': fields})


def fields(kind, names):
    return [(name, kind) for name in names.split()]


Coord = structure('Coord', fields(I32, 'x y'))
Handle = structure('Handle', fields(U32, 'slot generation'))
Info = structure('Info', fields(U64, 'revision day cells individuals aggregated water carbon nitrogen stored_chunks resident_chunks')
                 + fields(U32, 'mode paged_water paged_fauna reserved'))
Species = structure('Species', fields(U32, 'id prey') + fields(U64, 'food metabolism thirst body_capacity offspring')
                    + fields(U32, 'maturity lifespan breeding mutation browse_mask assimilation social gestation_days juvenile_food juvenile_metabolism memory_days'))
Strain = structure('Strain', fields(U32, 'id transmission recovery immunity_days virulence shedding decay environmental'))
Animal = structure('Animal', fields(I64, 'x y') + fields(U64, 'carbon nitrogen energy') + fields(Handle, 'mother father')
                   + fields(U32, 'species age female') + [('alleles', U16*12)])
Individual = structure('Individual', [('handle', Handle), ('animal', Animal)])
Water = structure('Water', fields(U64, 'capacity water oxygen mineral_n producer_c producer_n grazer_c grazer_n predator_c predator_n detritus_c detritus_n')
                  + fields(U32, 'production grazing hunting respiration aeration'))
Command = structure('Command', [('kind', U32), ('x', I32), ('y', I32), ('species', U32), ('carbon', U64), ('nitrogen', U64)])
Flux = structure('Flux', fields(U64, 'precipitation evaporation transpiration overflow fire_water assimilation respiration combustion nitrogen_emission '
                             'aquatic_carbon_in aquatic_carbon_out aquatic_water_out aquatic_nitrogen_out oxygen_in oxygen_out drinking animal_respiration '
                             'births deaths predation new_infections groups fissions fusions'))
Audit = structure('Audit', [('worst_permille', U32*12)] + fields(U32, 'first_exceeded_day candidate_failed accepted'))


def scalar(kind, value):
    signed = kind in (I32, I64)
    bits = C.sizeof(kind)*8
    return integer(value, -(1 << (bits-1)) if signed else 0, (1 << (bits-signed))-1)


def assign(value, data, forbidden=()):
    allowed = dict(value._fields_)
    if not isinstance(data, dict) or set(data)-set(allowed) or set(data)&set(forbidden):
        raise ValueError('unexpected fields')
    for name, raw in data.items():
        kind = allowed[name]
        if kind == U16*12:
            if not isinstance(raw, list) or len(raw) != 12:
                raise ValueError('genome requires 12 alleles')
            setattr(value, name, kind(*(scalar(U16, n) for n in raw)))
        elif kind is Handle:
            if not isinstance(raw, dict) or set(raw) != {'slot', 'generation'}:
                raise ValueError('invalid animal handle')
            setattr(value, name, assign(Handle(), raw))
        else:
            setattr(value, name, scalar(kind, raw))
    return value


def view(value):
    if isinstance(value, C.Array):
        return [view(v) for v in value]
    if isinstance(value, C.Structure):
        return {name: view(getattr(value, name)) for name, _ in value._fields_}
    return value


def point(value):
    if not isinstance(value, (list, tuple)) or len(value) != 2:
        raise ValueError('coordinate requires x,y')
    return Coord(*(scalar(I32, v) for v in value))


def path(value):
    raw = str(Path(value).resolve()).encode('utf-8')
    if not raw or b'\0' in raw or len(raw) >= 32768:
        raise ValueError('path limit')
    return raw


def buffer(data, limit):
    if not isinstance(data, bytes) or not HEADER.size <= len(data) <= limit:
        raise ValueError('frame limit')
    return C.create_string_buffer(data)


def bind(library):
    lib = C.CDLL(str(Path(library).resolve()))
    P = C.POINTER
    signatures = {
        'abi': (U32, []), 'error': (C.c_char_p, []), 'destroy': (None, [PTR]),
        'from_land': (I32, [PTR, U64, U64, P(PTR)]),
        'atlas_from_land': (I32, [PTR, U64, U64, C.c_char_p, P(PTR)]),
        'load': (I32, [PTR, U64, P(PTR)]),
        'open_catalog': (I32, [C.c_char_p, C.c_char_p, U32, U32, P(PTR)]),
        'get_clock': (I32, [PTR, P(U64), P(U64), P(U64), P(U64)]),
        'get_info': (I32, [PTR, P(Info)]), 'step': (I32, [PTR, U64, U32]),
        'apply_land': (I32, [PTR, U64, P(Command), U64]),
        'read_cells': (I32, [PTR, U64, P(Coord), U64, P(Cell), P(C.c_uint8)]),
        'read_animals': (I32, [PTR, U64, U64, P(Individual), U64, P(U64)]),
        'read_animal': (I32, [PTR, U64, Handle, P(Animal)]),
        'read_water': (I32, [PTR, U64, U32, P(Water)]),
        'read_flux': (I32, [PTR, U64, P(Flux)]),
        'read_infection': (I32, [PTR, U64, Handle, U32, P(U32), P(U32)]),
        'register_species': (I32, [PTR, U64, P(Species)]),
        'register_strain': (I32, [PTR, U64, P(Strain)]),
        'spawn': (I32, [PTR, U64, P(Animal), P(Handle)]),
        'infect': (I32, [PTR, U64, Handle, U32]),
        'barrier': (I32, [PTR, U64, Coord, U32]),
        'route': (I32, [PTR, U64, U32, Coord, Coord]),
        'add_water': (I32, [PTR, U64, U32, P(Water)]),
        'connect_water': (I32, [PTR, U64, U32, U32, U32]),
        'water_port': (I32, [PTR, U64, Coord, U32, U32]),
        'focus': (I32, [PTR, U64, P(Coord), U64, U64]),
        'page_water': (I32, [PTR, U64, U32]), 'page_fauna': (I32, [PTR, U64, U32, U32]),
        'focus_cohorts': (I32, [PTR, U64, P(Coord), U64, U32, U32, U32, U32, U32, P(Audit)]),
        'promote': (I32, [PTR, U64]), 'digest': (I32, [PTR, U64, P(U64)]),
        'replay': (I32, [PTR, U64, PTR, U64, U32]),
        'save': (I32, [PTR, U64, PTR, U64, P(U64)]),
        'save_catalog': (I32, [PTR, U64, C.c_char_p, U32]),
    }
    for name, kind in [('species', Species), ('strain', Strain), ('animal', Animal), ('water', Water)]:
        signatures['default_'+name] = I32, [P(kind)]
    for name, (restype, args) in signatures.items():
        fn = getattr(lib, 'eco_sim_'+name)
        fn.restype, fn.argtypes = restype, args
    if lib.eco_sim_abi() != 1:
        raise NativeError('unsupported coupled ABI')
    return lib


class Simulation:
    """Explicit single-owner lifetime. Do not share across threads."""
    def __init__(self, library):
        self.lib = bind(library)
        self.handle = PTR()

    def call(self, name, *args):
        status = getattr(self.lib, 'eco_sim_'+name)(*args)
        if status:
            raise NativeError(f'{status}: {self.lib.eco_sim_error().decode("utf-8", "replace")}')

    @classmethod
    def load(cls, library, data):
        s = cls(library)
        s.call('load', buffer(data, FRAME_LIMIT), len(data), C.byref(s.handle))
        return s

    @classmethod
    def from_land(cls, library, data, capacity=4096, scratch=None):
        s = cls(library)
        cap = integer(capacity, 1, 1000000)
        args = (buffer(data, FRAME_LIMIT), len(data), cap)
        if scratch is None:
            s.call('from_land', *args, C.byref(s.handle))
        else:
            s.call('atlas_from_land', *args, path(scratch), C.byref(s.handle))
        return s

    @classmethod
    def open_catalog(cls, library, directory, scratch, paged_water=False, fauna_cache_pages=0):
        s = cls(library)
        if type(paged_water) is not bool:
            raise ValueError('paging flag')
        s.call('open_catalog', path(directory), path(scratch), int(paged_water), integer(fauna_cache_pages, 0, 1024), C.byref(s.handle))
        return s

    def close(self):
        if self.handle:
            self.lib.eco_sim_destroy(self.handle)
            self.handle = PTR()

    def __enter__(self):
        if not self.handle:
            raise NativeError('closed simulation')
        return self

    def __exit__(self, *_):
        self.close()

    def info(self):
        if not self.handle:
            raise NativeError('closed simulation')
        out = Info()
        self.call('get_info', self.handle, C.byref(out))
        return view(out)

    def clock(self):
        if not self.handle:
            raise NativeError('closed simulation')
        rev, day, cells, individuals = U64(), U64(), U64(), U64()
        self.call('get_clock', self.handle, C.byref(rev), C.byref(day), C.byref(cells), C.byref(individuals))
        return dict(revision=rev.value, day=day.value, cells=cells.value, individuals=individuals.value)

    def query(self, name, *args):
        self.call(name, self.handle, self.clock()['revision'], *args)

    def default(self, name, kind, data, forbidden=()):
        result = kind()
        self.call('default_'+name, C.byref(result))
        return assign(result, data, forbidden)

    def register_species(self, data):
        self.query('register_species', C.byref(self.default('species', Species, data)))

    def register_strain(self, data):
        self.query('register_strain', C.byref(self.default('strain', Strain, data)))

    def spawn(self, data):
        out = Handle()
        self.query('spawn', C.byref(self.default('animal', Animal, data)), C.byref(out))
        return view(out)

    def infect(self, handle, strain):
        self.query('infect', assign(Handle(), handle), scalar(U32, strain))

    def add_water(self, ident, data):
        self.query('add_water', scalar(U32, ident), C.byref(self.default('water', Water, data)))

    def connect_water(self, source, target, fraction):
        self.query('connect_water', scalar(U32, source), scalar(U32, target), integer(fraction, 0, 1000))

    def water_port(self, coord, body, fraction):
        self.query('water_port', point(coord), scalar(U32, body), integer(fraction, 0, 1000))

    def barrier(self, coord, cost):
        self.query('barrier', point(coord), integer(cost, 0, 1000))

    def route(self, species, summer, winter):
        self.query('route', scalar(U32, species), point(summer), point(winter))

    def step(self, workers=1):
        self.query('step', integer(workers, 1, 64))

    def replay(self, data, workers=1):
        self.query('replay', buffer(data, JOURNAL_LIMIT), len(data), integer(workers, 1, 64))

    def apply_land(self, commands):
        if not isinstance(commands, list) or not 1 <= len(commands) <= 65536:
            raise ValueError('command limit')
        array = (Command*len(commands))(*(assign(Command(), c) for c in commands))
        self.query('apply_land', array, len(commands))

    def cells(self, points):
        if not isinstance(points, (list, tuple)) or len(points) > 4096:
            raise ValueError('page limit')
        n = len(points)
        coords = (Coord*n)(*(point(p) for p in points))
        out, present = (Cell*n)(), (C.c_uint8*n)()
        self.query('read_cells', coords, n, out, present)
        return [view(out[i]) if present[i] else None for i in range(n)]

    def sample_region(self, subscription):
        """Sample a bounded inclusive rectangle without scanning other Atlas chunks."""
        x0, y0, x1, y1 = subscription.bounds
        width, height = x1-x0+1, y1-y0+1
        if width*height > 65536:
            raise ValueError('region sample area limit')
        before = self.clock()['revision']
        def pages():
            page = []
            for y in range(y0, y1+1):
                for x in range(x0, x1+1):
                    page.append((x, y))
                    if len(page) == 4096:
                        yield [c for c in self.cells(page) if c is not None]
                        page = []
            if page:
                yield [c for c in self.cells(page) if c is not None]
            if self.clock()['revision'] != before:
                raise NativeError('region changed while sampling')
        subscription.sample(before, pages())

    def animals(self, offset=0, capacity=256):
        capacity = integer(capacity, 1, 4096)
        out, count = (Individual*capacity)(), U64()
        self.query('read_animals', scalar(U64, offset), out, capacity, C.byref(count))
        if count.value > capacity:
            raise NativeError('invalid native page')
        return [view(out[i]) for i in range(count.value)]

    def animal(self, handle):
        out = Animal()
        self.query('read_animal', assign(Handle(), handle), C.byref(out))
        return view(out)

    def infection(self, handle, strain):
        rem, immune = U32(), U32()
        self.query('read_infection', assign(Handle(), handle), scalar(U32, strain), C.byref(rem), C.byref(immune))
        return dict(remaining=rem.value, immune=immune.value)

    def water(self, ident):
        out = Water()
        self.query('read_water', scalar(U32, ident), C.byref(out))
        return view(out)

    def flux(self):
        out = Flux()
        self.query('read_flux', C.byref(out))
        return view(out)

    def focus(self, points, budget):
        if not isinstance(points, (list, tuple)) or len(points) > 64:
            raise ValueError('focus limit')
        coords = (Coord*len(points))(*(point(p) for p in points))
        self.query('focus', coords, len(points), integer(budget, 0, 65536))

    def page_water(self, enabled):
        if type(enabled) is not bool:
            raise ValueError('paging flag')
        self.query('page_water', int(enabled))

    def page_fauna(self, enabled, cache=8):
        if type(enabled) is not bool:
            raise ValueError('paging flag')
        self.query('page_fauna', int(enabled), integer(cache, 1 if enabled else 0, 1024))

    def focus_cohorts(self, points, radius, minimum_group, days, tolerance, workers=1):
        if not isinstance(points, (list, tuple)) or len(points) > 64:
            raise ValueError('focus limit')
        coords = (Coord*len(points))(*(point(p) for p in points))
        out = Audit()
        self.query('focus_cohorts', coords, len(points), scalar(U32, radius), scalar(U32, minimum_group),
                   integer(days, 1, 30), integer(tolerance, 0, 2000), integer(workers, 1, 64), C.byref(out))
        return view(out)

    def promote(self):
        self.query('promote')

    def digest(self):
        out = U64()
        self.query('digest', C.byref(out))
        return out.value

    def save(self):
        rev, size = self.clock()['revision'], U64()
        self.call('save', self.handle, rev, None, 0, C.byref(size))
        if not HEADER.size <= size.value <= FRAME_LIMIT:
            raise NativeError('native frame limit')
        data = C.create_string_buffer(size.value)
        self.call('save', self.handle, rev, data, len(data), C.byref(size))
        if size.value != len(data):
            raise NativeError('native frame size changed')
        return data.raw

    def save_catalog(self, directory, paged=True):
        if type(paged) is not bool:
            raise ValueError('paging flag')
        self.query('save_catalog', path(directory), int(paged))
