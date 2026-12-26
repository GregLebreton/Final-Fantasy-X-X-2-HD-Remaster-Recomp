"""Read files out of the game's SRYK (.vbf) archives, for research tools (no game data is kept in
the project). Layout: 'SRYK', u32 header length, u64 file count, an MD5 per file, a 32-byte entry
per file (u32 first block, u32 -, u64 size, u64 data offset, u64 name offset), u32 name-table size,
the names, then a u16 per 64 KiB block: its stored size (0: 65536). A block stored smaller than it
is is zlib.
  python tools/vbf.py <archive> list [substring]
  python tools/vbf.py <archive> extract <out-dir> <substring> [...]"""
import os, struct, sys, zlib

class Vbf:
    def __init__(self, path):
        self.f = open(path, 'rb')
        magic, hl, n = struct.unpack('<4sIQ', self.f.read(16))
        assert magic == b'SRYK', magic
        self.f.seek(16 + 16 * n)
        ents = self.f.read(32 * n)
        nsz = struct.unpack('<I', self.f.read(4))[0]
        names = self.f.read(nsz - 4)
        blocks_raw = self.f.read(hl - (16 + 48 * n + nsz))
        self.blocks = struct.unpack(f'<{len(blocks_raw) // 2}H', blocks_raw[:len(blocks_raw) // 2 * 2])
        self.files = {}
        for i in range(n):
            b0, _, size, off, noff = struct.unpack_from('<IIQQQ', ents, 32 * i)
            name = names[noff:names.index(b'\0', noff)].decode('ascii', 'replace')
            self.files[name] = (b0, size, off)

    def read(self, name):
        b0, size, off = self.files[name]
        out = bytearray()
        self.f.seek(off)
        b = b0
        while len(out) < size:
            want = min(65536, size - len(out))
            stored = self.blocks[b] or 65536
            data = self.f.read(stored)
            out += zlib.decompress(data) if stored < want else data
            b += 1
        return bytes(out[:size])

if __name__ == '__main__':
    v = Vbf(sys.argv[1])
    if sys.argv[2] == 'list':
        for k in v.files:
            if len(sys.argv) < 4 or sys.argv[3] in k: print(k, v.files[k][1])
    else:
        out = sys.argv[3]
        n = 0
        for k in v.files:
            if any(s in k for s in sys.argv[4:]):
                p = os.path.join(out, k)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                open(p, 'wb').write(v.read(k)); n += 1
        print(n, 'files')
