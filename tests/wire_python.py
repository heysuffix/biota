import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from eco_wire import crc32c, frame, unframe, journal, digest

fixture = {'initial_digest': 42, 'initial_day': 7, 'records': [
    {'day': 7, 'operation': 1, 'commands': [{'kind': 2, 'x': -2147483648, 'y': 2147483647, 'species': 3, 'carbon': 100, 'nitrogen': 10}]},
    {'day': 7, 'operation': 2, 'commands': []},
    {'day': 8, 'operation': 1, 'commands': [{'kind': 0, 'x': -5, 'y': 9, 'species': 0, 'carbon': 123, 'nitrogen': 0}]},
]}
expected = '45434f4652414d450100030088000000000000004d038bef2a0000000000000007000000000000000300000000000000070000000000000001000000010000000200000000000080ffffff7f0300000064000000000000000a00000000000000070000000000000002000000000000000800000000000000010000000100000000000000fbffffff09000000000000007b000000000000000000000000000000'
assert crc32c(b'123456789') == 0xe3069283
assert digest(b'hello') == 0xa430d84680aabd0b
assert journal(fixture).hex() == expected
assert unframe(frame(1, b'a\0b'), 1) == b'a\0b'
for i in range(len(bytes.fromhex(expected))):
    corrupt = bytearray.fromhex(expected)
    corrupt[i] ^= 1
    try:
        unframe(corrupt, 3)
    except ValueError:
        continue
    raise AssertionError(f'corrupt byte {i} accepted')
for kind in (4, 5):
    data = journal(fixture, kind)
    assert unframe(data, kind) == unframe(bytes.fromhex(expected), 3)
    try:
        unframe(data, 3)
    except ValueError:
        pass
    else:
        raise AssertionError('accepted wrong journal domain')
fixture['records'][0]['commands'][0]['x'] = True
try:
    journal(fixture)
except ValueError:
    pass
else:
    raise AssertionError('accepted boolean coordinate')
print(expected)
