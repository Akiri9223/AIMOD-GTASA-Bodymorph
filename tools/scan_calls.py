import struct
import sys

path = sys.argv[1]
data = open(path, "rb").read()

pe = struct.unpack_from("<I", data, 0x3C)[0]
machine, nsec, _, _, _, optsize, _ = struct.unpack_from("<HHIIIHH", data, pe + 4)
opt = pe + 24
imagebase = struct.unpack_from("<I", data, opt + 28)[0]

secs = []
so = opt + optsize
for i in range(nsec):
    off = so + i * 40
    name = data[off:off + 8].rstrip(b"\0").decode(errors="replace")
    vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
    secs.append((name, va, vsize, rawptr, rawsize))


def off(va):
    rva = va - imagebase
    for name, sva, vsize, rawptr, rawsize in secs:
        if sva <= rva < sva + max(vsize, rawsize):
            return rawptr + (rva - sva)
    return None


def va_of(o):
    for name, sva, vsize, rawptr, rawsize in secs:
        if rawptr <= o < rawptr + rawsize:
            return imagebase + sva + (o - rawptr)
    return None


# Scan a function range for E8 calls and print target + first bytes.
start = int(sys.argv[2], 16)
end = int(sys.argv[3], 16)
o = off(start)
oend = off(end)
while o < oend:
    if data[o] == 0xE8:
        rel = struct.unpack_from("<i", data, o + 1)[0]
        src = va_of(o)
        dst = src + 5 + rel
        do = off(dst)
        blob = data[do:do + 10].hex(" ") if do else "??"
        print(f"call at {src:#08x} -> {dst:#08x} : {blob}")
        o += 5
    else:
        o += 1
