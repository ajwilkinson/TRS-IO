#!/usr/bin/env python3
"""Write a TRS-80 /CMD file.

  mkcmd.py bin <file.bin> <load-addr> <entry-addr> <out.cmd>
  mkcmd.py ihx <file.ihx> <entry-addr> <out.cmd>

Load records: 01, length (bytes + 2, 0 means 256), address, data.
Transfer record: 02 02 address.
"""
import sys


def chunks(segments):
    for addr, data in segments:
        for i in range(0, len(data), 252):
            yield addr + i, data[i:i + 252]


def write_cmd(segments, entry, out):
    buf = bytearray()
    for addr, data in chunks(segments):
        buf += bytes([0x01, (len(data) + 2) & 0xFF, addr & 0xFF, addr >> 8])
        buf += data
    buf += bytes([0x02, 0x02, entry & 0xFF, entry >> 8])
    open(out, "wb").write(buf)


def read_ihx(path):
    mem = {}
    for line in open(path):
        line = line.strip()
        if not line.startswith(":"):
            continue
        raw = bytes.fromhex(line[1:])
        n, addr, typ = raw[0], (raw[1] << 8) | raw[2], raw[3]
        if typ == 0:
            for i, b in enumerate(raw[4:4 + n]):
                mem[addr + i] = b
    segments = []
    for a in sorted(mem):
        if segments and segments[-1][0] + len(segments[-1][1]) == a:
            segments[-1][1].append(mem[a])
        else:
            segments.append((a, bytearray([mem[a]])))
    return segments


if sys.argv[1] == "bin":
    data = open(sys.argv[2], "rb").read()
    write_cmd([(int(sys.argv[3], 0), data)], int(sys.argv[4], 0), sys.argv[5])
elif sys.argv[1] == "ihx":
    write_cmd(read_ihx(sys.argv[2]), int(sys.argv[3], 0), sys.argv[4])
else:
    sys.exit(__doc__)
