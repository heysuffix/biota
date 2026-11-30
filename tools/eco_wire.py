#!/usr/bin/env python3
"""Portable Eco frame and command-journal encoder (standard library only)."""
import argparse
import json
import struct
from pathlib import Path

HEADER = struct.Struct('<8sHHQI')
MAX_PAYLOAD = 256 * 1024 * 1024
MAX_JOURNAL = 4 * 1024 * 1024
KINDS = {'landscape': 1, 'ecosystem': 2, 'commands': 3, 'ecosystem_commands': 4, 'atlas_commands': 5}
U64 = (1 << 64) - 1
U32 = (1 << 32) - 1


def crc32c(data):
    crc = U32
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82F63B78 if crc & 1 else 0)
    return crc ^ U32


def frame(kind, payload):
    if kind not in KINDS.values() or len(payload) > MAX_PAYLOAD:
        raise ValueError('frame limit or kind')
    return HEADER.pack(b'ECOFRAME', 1, kind, len(payload), crc32c(payload)) + payload


def unframe(data, expected):
    if len(data) < HEADER.size:
        raise ValueError('truncated frame')
    magic, version, kind, size, checksum = HEADER.unpack_from(data)
    if magic != b'ECOFRAME' or version != 1 or kind != expected or kind not in KINDS.values():
        raise ValueError('frame header')
    if size > MAX_PAYLOAD or size != len(data) - HEADER.size:
        raise ValueError('frame length')
    payload = data[HEADER.size:]
    if crc32c(payload) != checksum:
        raise ValueError('frame checksum')
    return payload


def digest(payload):
    value = 14695981039346656037
    for b in payload:
        value = ((value ^ b) * 1099511628211) & U64
    return value


def integer(value, lo, hi):
    if type(value) is not int or not lo <= value <= hi:
        raise ValueError('integer range')
    return value


def fields(value, names):
    if not isinstance(value, dict) or set(value) != set(names.split()):
        raise ValueError('unexpected or missing field')


def journal(value, kind=3):
    if kind not in (3, 4, 5):
        raise ValueError('journal kind')
    fields(value, 'initial_digest initial_day records')
    day = integer(value['initial_day'], 0, U64)
    records = value['records']
    if not isinstance(records, list) or not 1 <= len(records) <= 4096:
        raise ValueError('record limit')
    out = bytearray(struct.pack('<QQII', integer(value['initial_digest'], 0, U64), day, len(records), 0))
    total = 0
    for record in records:
        fields(record, 'day operation commands')
        if integer(record['day'], 0, U64) != day:
            raise ValueError('journal day mismatch')
        op = integer(record['operation'], 1, 2)
        commands = record['commands']
        if not isinstance(commands, list) or total + len(commands) > 65536:
            raise ValueError('command limit')
        if op == 2 and (commands or day == U64) or op == 1 and not commands:
            raise ValueError('invalid operation')
        out.extend(struct.pack('<QII', day, op, len(commands)))
        if op == 2:
            day += 1
        total += len(commands)
        for c in commands:
            fields(c, 'kind x y species carbon nitrogen')
            k = integer(c['kind'], 0, 7)
            x = integer(c['x'], -(1 << 31), (1 << 31) - 1)
            y = integer(c['y'], -(1 << 31), (1 << 31) - 1)
            s = integer(c['species'], 0, U32)
            a = integer(c['carbon'], 0, 10**9)
            n = integer(c['nitrogen'], 0, 10**9)
            if (k in (0, 1) and (s or n) or k in (2, 3) and (not s or not a)
                    or k in (4, 7) and (not s or n) or k in (5, 6) and (s or a or n)
                    or k == 7 and a > 1000):
                raise ValueError('noncanonical command')
            out.extend(struct.pack('<IiiIQQ', k, x, y, s, a, n))
    if len(out) > MAX_JOURNAL:
        raise ValueError('journal byte limit')
    return frame(kind, out)


def read_bounded(path, limit):
    with Path(path).open('rb') as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise ValueError('input byte limit')
    return data


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('duplicate JSON key')
        result[key] = value
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['wrap', 'unwrap', 'digest', 'journal'])
    parser.add_argument('source')
    parser.add_argument('destination', nargs='?')
    parser.add_argument('--kind', choices=['landscape', 'ecosystem', 'atlas'], default='landscape')
    args = parser.parse_args()
    try:
        if args.kind == 'atlas' and args.action != 'journal':
            raise ValueError('Atlas is a directory catalog; use its native digest')
        if args.action == 'digest':
            print(digest(unframe(read_bounded(args.source, MAX_PAYLOAD + HEADER.size), KINDS[args.kind])))
            return
        if not args.destination:
            raise ValueError('destination required')
        if args.action == 'journal':
            data = journal(json.loads(read_bounded(args.source, 16 * 1024 * 1024), object_pairs_hook=unique),
                           {'landscape': 3, 'ecosystem': 4, 'atlas': 5}[args.kind])
        elif args.action == 'wrap':
            data = frame(KINDS[args.kind], read_bounded(args.source, MAX_PAYLOAD))
        else:
            data = unframe(read_bounded(args.source, MAX_PAYLOAD + HEADER.size), KINDS[args.kind])
        # Exclusive output prevents accidentally overwriting the original checkpoint.
        with Path(args.destination).open('xb') as stream:
            stream.write(data)
    except (ValueError, OSError, RecursionError) as exc:
        parser.exit(1, f'{exc}\n')


if __name__ == '__main__':
    main()
