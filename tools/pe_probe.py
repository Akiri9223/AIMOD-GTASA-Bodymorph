import struct
import sys

path = sys.argv[1]
data = open(path, "rb").read()

pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe + 4] == b"PE\0\0", "not a PE file"
machine, nsec, _, _, _, optsize, _ = struct.unpack_from("<HHIIIHH", data, pe + 4)
opt = pe + 24
magic = struct.unpack_from("<H", data, opt)[0]
imagebase = struct.unpack_from("<I", data, opt + 28)[0]
print(f"machine={machine:#06x} sections={nsec} imagebase={imagebase:#010x} optmagic={magic:#06x}")
print(f"file size={len(data)}")

secs = []
so = opt + optsize
for i in range(nsec):
    off = so + i * 40
    name = data[off:off + 8].rstrip(b"\0").decode(errors="replace")
    vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
    secs.append((name, va, vsize, rawptr, rawsize))
    print(f"{name:8s} va={va:#08x} vsize={vsize:#08x} raw={rawptr:#08x} rawsize={rawsize:#08x}")


def rva_to_off(rva):
    for name, va, vsize, rawptr, rawsize in secs:
        if va <= rva < va + max(vsize, rawsize):
            return rawptr + (rva - va)
    return None


targets = [0x5A55A0, 0x5A6040, 0x5A8390, 0x5A82C0, 0x5A69D0, 0x5A4940, 0x5A4F10]
print()
for t in targets:
    o = rva_to_off(t - imagebase)
    print(f"VA {t:#08x} -> file {o:#08x}: {data[o:o+32].hex(' ')}")

text = next(s for s in secs if s[0] == ".text")
_, tva, _, traw, trawsize = text
text_end = min(traw + trawsize, len(data))

print()
for target in (0x5A55A0, 0x5A82C0, 0x5A6040, 0x5A4940, 0x5A4F10):
    hits = []
    for i in range(traw, text_end - 5):
        if data[i] == 0xE8:
            rel = struct.unpack_from("<i", data, i + 1)[0]
            va = imagebase + tva + (i - traw)
            if va + 5 + rel == target:
                hits.append(va)
    print(f"call sites -> {target:#08x}: " + ", ".join(f"{h:#08x}" for h in hits[:10]) + (f" ... ({len(hits)} total)" if len(hits) > 10 else ""))
