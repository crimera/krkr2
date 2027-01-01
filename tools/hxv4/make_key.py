#!/usr/bin/env python3
# Based on xp3_inspect.py from capacitor1/xp3hxv4 (GPL-3.0); see CREDITS.md.
"""Convert a recovered Hxv4 parameter JSON into the engine's hxv4.key file.

Usage: make_key.py PARAMS.json OUT.key [--suffix xp3hnp]
The output holds game-specific key material: never commit or redistribute it.
"""
import argparse
import json
import struct

# Operation addresses in the parameter file, in engine operation order.
OPS = [0x51D90, 0x17C60, 0x17C50, 0x17CB0, 0x17CD0, 0x17CF0, 0x17D10,
       0x17D30, 0x17D50, 0x17D70, 0x17DA0, 0x17DB0, 0x17DD0, 0x17DE0,
       0x17DF0, 0x17E00, 0x17E10, 0x17E30, 0x17E50, 0x17E60, 0x17E80]

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("params")
p.add_argument("out")
p.add_argument("--suffix", default="xp3hnp")
a = p.parse_args()
with open(a.params, encoding="utf-8") as f:
    d = json.load(f)
out = bytearray(b"HXV4KEY1")
u32 = lambda *v: out.extend(struct.pack(f"<{len(v)}I", *v))
u32(*d["holder_words"][:6])
u32(len(d["context_u32"]), *d["context_u32"])
assert len(d["lanes"]) == 128
for lane in d["lanes"]:
    u32(len(lane["records"]))
    for param, op in lane["records"]:
        u32(param & 0xFFFFFFFF, OPS.index(op))
for name, size in (("hxv4_key", 32), ("hxv4_nonce0", 24), ("hxv4_nonce1", 24)):
    value = bytes.fromhex(d[name])
    assert len(value) == size
    out += value
u32(len(a.suffix))
out += a.suffix.encode("utf-16le")
with open(a.out, "wb") as f:
    f.write(out)
print(f"wrote {a.out} ({len(out)} bytes)")
