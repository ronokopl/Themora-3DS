# Writes the title version into a CIA's TMD and ticket.
# (makerom here ignores -minor, so 2.4.1 came out as 2.0.1 and the 3DS refused updates as
# downgrades.) Usage: set_cia_version.py file.cia 2.4.1
import struct, sys

def al(x):
    return (x + 63) // 64 * 64

SIG_LEN = {0x10000: 0x240, 0x10001: 0x140, 0x10002: 0x80, 0x10003: 0x240, 0x10004: 0x140, 0x10005: 0x80}

def body(d, off):
    return off + SIG_LEN[struct.unpack('>I', d[off:off + 4])[0]]

path, ver = sys.argv[1], sys.argv[2]
a, b, c = (int(x) for x in ver.split('.'))
assert a < 64 and b < 64 and c < 16, 'version parts too large'
v = (a << 10) | (b << 4) | c
d = bytearray(open(path, 'rb').read())
hs, _, _, cs, ts = struct.unpack('<IHHII', d[:0x10])
tik = al(hs) + al(cs)
tmd = tik + al(ts)
struct.pack_into('>H', d, body(d, tmd) + 0x9C, v)   # TMD title version
struct.pack_into('>H', d, body(d, tik) + 0xA6, v)   # ticket version
open(path, 'wb').write(d)
print('CIA title version %s (%d)' % (ver, v))
