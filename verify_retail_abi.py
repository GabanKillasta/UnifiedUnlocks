"""Read-only check of the engine ABI used for convar setter dispatch.

No game DLL is loaded or injected. The known retail file is parsed as PE data.
"""
from pathlib import Path
import hashlib
import json
import struct
import sys

engine = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('F:/SteamLibrary/steamapps/common/Titanfall2/bin/x64_retail/engine.dll')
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
def retail_image(path, expected_hash):
    blob = path.read_bytes()
    assert hashlib.sha256(blob).hexdigest() == expected_hash, f'Unsupported retail module: {path.name}'
    header = struct.unpack_from('<I', blob, 60)[0]
    section_count = struct.unpack_from('<H', blob, header + 6)[0]
    opt_length = struct.unpack_from('<H', blob, header + 20)[0]
    spans = []
    for i in range(section_count):
        offset = header + 24 + opt_length + i * 40
        virtual_size, address, raw_size, start = struct.unpack_from('<4I', blob, offset + 8)
        spans.append((address, max(virtual_size, raw_size), start))

    def at(rva, length):
        start = next(start + rva - address for address, size, start in spans if address <= rva < address + size)
        return blob[start:start + length]
    return blob, at


client_hash = '002b36487fec7c98882929fbccdb506d0146bbf3270cbb964a4d21c5edf7eebc'
client_data, client_at = retail_image(engine.with_name('client.dll'), client_hash)
# mov eax,[client+2E3B0A8]; ret (configured row count)
assert client_at(0x5D1380, 7) == bytes.fromhex('8B 05 22 9D 86 02 C3')
# mov rax,[client+2E3B0B0] (engine-owned camo binding array;
# the remainder of this function indexes the array with its argument).
assert client_at(0x5D1390, 7) == bytes.fromhex('48 8B 05 19 9D 86 02')
assert b'texture/models/camo_skins/%s.rpak\0' in client_data
assert b'camo_skins\0' in client_data and b'scripts/skins.rson\0' in client_data
rtech_hash = 'd7d7230dea3ed959422c3503f9e7c477dc356ff6cd9c3199d75a64f2bbc161df'
rtech_data, rtech_at = retail_image(engine.with_name('rtech_game.dll'), rtech_hash)
# Pak_SetLoadFuncs stores rtech+97D0 at slot68. The callee overwrites RDX
# immediately and consumes only RCX; the extra retail no-op is not an argument.
assert rtech_at(0x10B6B, 11) == bytes.fromhex('48 8D 05 5E 8C FF FF 48 89 43 68')
assert rtech_at(0x97D4, 7) == bytes.fromhex('48 8D 15 35 A0 FF FF')
assert rtech_at(0x97F2, 5) == bytes.fromhex('E9 59 FF FF FF')
# Typed binding lookup layout used by the read-only resident checks.
assert rtech_at(0x975C, 5) == bytes.fromhex('25 FF FF 01 00')
assert rtech_at(0x9766, 8) == bytes.fromhex('4D 8B 84 D2 00 06 00 00')
assert rtech_at(0x9796, 8) == bytes.fromhex('41 8B 84 D2 0C 06 00 00')
assert rtech_at(0x97A2, 9) == bytes.fromhex('41 0F B6 84 CA 10 06 20 00')
assert rtech_at(0x97BB, 6) == bytes.fromhex('42 0F AF 44 11 34')
assert rtech_at(0x97C1, 5) == bytes.fromhex('4A 03 44 11 28')
# Script_GetFirstPersonProxy calls this serial-checked CPlayer getter.
assert client_at(0x2CC490, 6) == bytes.fromhex('8B 91 EC 2B 00 00')
assert client_at(0x2CC4A7, 7) == bytes.fromhex('48 8B 05 82 2B 84 00')
assert client_at(0x2CC4B5, 4) == bytes.fromhex('39 54 01 10')
# The owned-Titan route uses these three actual handle fields. Resolve them
# read-only with the same low16-index/high16-serial scheme as these getters.
assert client_at(0xB5C66, 6) == bytes.fromhex('8B 91 D0 15 00 00')
assert client_at(0x89190, 6) == bytes.fromhex('8B 91 38 0B 00 00')
assert client_at(0x3EFEC0, 6) == bytes.fromhex('8B 91 04 01 00 00')
report = {
    'engine_sha256': expected, 'client_sha256': client_hash, 'rtech_game_sha256': rtech_hash,
    'int_iconvar_slot': 1, 'string_iconvar_slot': 3, 'retail_abi_verified': True,
    'camo_count_rva': '0x2E3B0A8', 'camo_array_rva': '0x2E3B0B0',
    'camo_count_getter_and_array_getter_bytes_verified': True,
    'pak_api_pointer_rva': '0x893800', 'pak_binding_by_path_offset': '0x68',
    'pak_binding_by_path_function_rva': 'rtech+0x97D0', 'pak_binding_by_path_arity': 1,
    'first_person_proxy_getter_rva': '0x2CC490', 'first_person_proxy_handle_offset': '0x2BEC',
    'entity_table_rva': '0xB0F030', 'entity_entry_stride': 32, 'entity_serial_offset': '0x10',
    'owned_titan_handle_chain': ['player+0x15D0', 'soul+0xB38', 'titan+0x104 boss equals local player'],
    'pak_api_layout_evidence': 'research/resident-assets-disasm.json',
    'camo_table_lifetime_evidence': 'research/bank-lifetime-evidence.json',
    'resident_asset_metadata_layout_verified': True,
}
Path(__file__).with_name('retail-abi-report.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
print(json.dumps(report))
