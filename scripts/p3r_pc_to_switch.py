#!/usr/bin/env python3
"""Convert Persona 3 Reload PC (Steam decrypted GVAS) SaveDataXXX -> Switch GVAS layout.

Discovered format difference (verified against a real Switch save):
  - Both share the identical GVAS header (0x000..0x593) and class
    /Script/xrd777.XRD777SaveGame, and the same SaveDataHeadder struct layout.
  - PC:  `SaveDataArea` = 26,459 repeated `UInt32Property` records (49 bytes each),
         each carrying (numeric ID, uint32 value). Sparse key->value stream.
  - Switch: `SaveDataArea` = one `ArrayProperty` of `ByteProperty` with
         917,888 bytes = 229,472 little-endian uint32, indexed directly by ID.
  - Structural sentinels at IDs 0,1,2,3,100,101,102,199,200,201,216,362,... match
    exactly between the two platforms, confirming a shared numeric ID space.

Conversion: SwitchArray[ID] = PC_value, rest zero-filled, written into a real
Switch save template so all GVAS framing / metadata stays byte-identical.
"""
import struct
import sys
from pathlib import Path

REC_PAT = (b'\x0d\x00\x00\x00SaveDataArea\x00'
           b'\x0f\x00\x00\x00UInt32Property\x00'
           b'\x04\x00\x00\x00')
ARR_OFF = 0x9c2          # offset of dense u32 array in Switch template
ARR_LEN = 917888         # 229472 * 4
U32_CAP = ARR_LEN // 4


def parse_pc_records(data: bytes) -> dict:
    recs = {}
    pos = 0
    while True:
        j = data.find(REC_PAT, pos)
        if j < 0:
            break
        rid, = struct.unpack_from('<I', data, j + 40)
        val, = struct.unpack_from('<I', data, j + 45)
        if rid < U32_CAP:
            recs[rid] = val
        pos = j + 49
    return recs


def convert(template: bytes, pc_data: bytes) -> bytes:
    assert template[:4] == b'GVAS' and pc_data[:4] == b'GVAS'
    assert template[0x571:0x593] == pc_data[0x571:0x593], 'class name differs'
    assert template[0x9b0:0x9bd] == b'ByteProperty\x00', 'template array layout differs'
    recs = parse_pc_records(pc_data)
    arr = bytearray(ARR_LEN)
    for rid, val in recs.items():
        struct.pack_into('<I', arr, rid * 4, val)
    out = bytearray(template)
    out[ARR_OFF:ARR_OFF + ARR_LEN] = arr
    return bytes(out), len(recs)


if __name__ == '__main__':
    tpl = Path(sys.argv[1]).read_bytes()
    src = Path(sys.argv[2]).read_bytes()
    dst = Path(sys.argv[3])
    out, n = convert(tpl, src)
    dst.write_bytes(out)
    print(f'OK {dst}: {len(out)} bytes, {n} PC records mapped into {U32_CAP} u32 slots')
