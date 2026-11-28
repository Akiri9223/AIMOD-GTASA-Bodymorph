import struct
import sys

path = sys.argv[1]
data = open(path, "rb").read()

pe = struct.unpack_from("<I", data, 0x3C)[0]
nsec = struct.unpack_from("<H", data, pe + 6)[0]
optsize = struct.unpack_from("<H", data, pe + 20)[0]
opt = pe + 24
imagebase = struct.unpack_from("<I", data, opt + 28)[0]

secs = []
so = opt + optsize
for i in range(nsec):
    off = so + i * 40
    vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, off + 8)
    secs.append((va, vsize, rawptr, rawsize))


def off(va):
    rva = va - imagebase
    for sva, vsize, rawptr, rawsize in secs:
        if sva <= rva < sva + max(vsize, rawsize):
            return rawptr + (rva - sva)
    return None


def va_of(o):
    for sva, vsize, rawptr, rawsize in secs:
        if rawptr <= o < rawptr + rawsize:
            return imagebase + sva + (o - rawptr)
    return None


text = next(s for s in secs if s[0] == 0x1000)
_, _, traw, trawsize = text
lo, hi = traw, min(traw + trawsize, len(data))

# mov eax,[esp+4] ; mov eax,[eax+XX] ; ret
prefix = bytes.fromhex("8b4424048b40")
for i in range(lo, hi - 8):
    if data[i:i + 6] == prefix and data[i + 7] == 0xC3:
        va = va_of(i)
        print(f"{va:#08x}: mov eax,[esp+4]; mov eax,[eax+{data[i+6]:#04x}]; ret")
