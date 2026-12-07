"""Read-only check of the engine ABI used for convar setter dispatch.

No game DLL is loaded or injected. The known retail file is parsed as PE data.
"""
from pathlib import Path
import argparse
import hashlib
import json
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('engine', type=Path, help='Path to the retail engine.dll to inspect as data')
parser.add_argument('--report', type=Path, help='Optional JSON report destination')
args = parser.parse_args()
engine = args.engine
data = engine.read_bytes()
expected = '58eb1a1b44b30275bdd21368de264d856bc310d37d93a0f76f111f0026913487'
assert hashlib.sha256(data).hexdigest() == expected, 'Unsupported retail engine build'
pe = struct.unpack_from('<I', data, 60)[0]
count = struct.unpack_from('<H', data, pe + 6)[0]
optional_length = struct.unpack_from('<H', data, pe + 20)[0]
image_base = struct.unpack_from('<Q', data, pe + 48)[0]
sections = []
for i in range(count):
    offset = pe + 24 + optional_length + i * 40
    virtual_size, virtual_address, raw_size, raw_offset = struct.unpack_from('<4I', data, offset + 8)
    sections.append((virtual_address, max(virtual_size, raw_size), raw_offset))


def raw(rva):
    return next(start + rva - address for address, size, start in sections if address <= rva < address + size)


def slot(table, index):
    return struct.unpack_from('<Q', data, raw(table) + index * 8)[0] - image_base


# Secondary IConVar thunk: load parent at subobject+8, then dispatch primary
# ConVar slot14(int) / slot12(string). Literal machine bytes pin the signatures.
assert slot(0x67FDC8, 1) == 0x4182C0
assert data[raw(0x4182C0):raw(0x4182C0) + 11] == bytes.fromhex('48 8B 49 08 48 8B 01 48 FF 60 70')
assert slot(0x67FDC8, 3) == 0x4182E0
assert data[raw(0x4182E0):raw(0x4182E0) + 11] == bytes.fromhex('48 8B 49 08 48 8B 01 48 FF 60 60')
assert slot(0x67FD28, 14) == 0x417CF0
assert slot(0x67FD28, 12) == 0x417DE0
assert data[raw(0x417CF0) + 10:raw(0x417CF0) + 18] == bytes.fromhex('8B FA 48 8B D9 3B 51 5C')  # int argument edx
assert data[raw(0x417DE0) + 13:raw(0x417DE0) + 16] == bytes.fromhex('48 8B FA')  # string argument rdx
report = {'engine_sha256': expected, 'int_iconvar_slot': 1, 'string_iconvar_slot': 3, 'retail_abi_verified': True}
if args.report is not None:
    args.report.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
print(json.dumps(report))
