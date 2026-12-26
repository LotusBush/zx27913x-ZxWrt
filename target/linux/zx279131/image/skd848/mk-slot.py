#!/usr/bin/env python3
"""Wrap a kernel FIT (.itb) in the SKD848 (ZX279131) ZTE slot header.

Header template is taken verbatim from the stock kernel0 slot header
(skd848_slot_hdr.bin); only FIT-dependent fields are patched:
  0x54 fit_total   = 0x1e0 + aligned FIT size
  0x58 fit_size    = FIT size
  0x60 fit_crc     = crc32(FIT)
  0x68 fit_total   (second copy)
  0x118 header_crc = crc32(header[0x14:0x118])   (131 zxboot checks here;
                                                  133 SG350H checks 0x110)
"""
import struct, sys, zlib

HDR = 0x1e0

def main():
    if len(sys.argv) < 4:
        sys.exit("usage: mk-slot.py <hdr.bin> <fit.itb> <out.bin>")
    hdr_path, fit_path, out_path = sys.argv[1], sys.argv[2], sys.argv[3]
    h = bytearray(open(hdr_path, "rb").read())
    if len(h) != HDR:
        sys.exit("bad slot header template")
    fit = open(fit_path, "rb").read()
    aligned = (len(fit) + 15) & ~15
    total = HDR + aligned
    struct.pack_into("<I", h, 0x54, total)
    struct.pack_into("<I", h, 0x58, len(fit))
    struct.pack_into("<I", h, 0x60, zlib.crc32(fit) & 0xffffffff)
    struct.pack_into("<I", h, 0x68, total)
    struct.pack_into("<I", h, 0x118, zlib.crc32(h[0x14:0x118]) & 0xffffffff)
    img = bytes(h) + fit
    padded = (len(img) + 15) & ~15
    img += b"\xff" * (padded - len(img))
    open(out_path, "wb").write(img)
    print(f"Created {out_path}: fit={len(fit)} B, slot={len(img)} B, crc32=0x{zlib.crc32(fit)&0xffffffff:08x}")

if __name__ == "__main__":
    main()
