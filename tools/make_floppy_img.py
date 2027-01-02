#!/usr/bin/env python3
"""Skapar en FAT12-diskettavbild (1,44 MB) av filerna i en katalog (utan underkataloger).

Användning: python make_floppy_img.py <katalog> <utfil.img> [volymnamn]
Avbilden är ingen startbar disk; den kopplas som B: i x86-spåret (otr_pc386).
"""
import os
import struct
import sys
import time

SECTOR = 512
TOTAL = 2880
FAT_SECTORS = 9
ROOT_ENTRIES = 224
ROOT_SECTORS = ROOT_ENTRIES * 32 // SECTOR
DATA_START = 1 + 2 * FAT_SECTORS + ROOT_SECTORS
CLUSTERS = TOTAL - DATA_START


def short_name(name, used):
    base, _, ext = name.upper().rpartition(".")
    if not base:
        base, ext = ext, ""
    keep = lambda s, n: "".join(c for c in s if c.isalnum() or c in "_-$~!#%&")[:n]
    b, e = keep(base, 8), keep(ext, 3)
    if not b:
        raise SystemExit(f"Ogiltigt filnamn: {name}")
    cand = (b, e)
    i = 1
    while cand in used:
        tail = f"~{i}"
        cand = (b[: 8 - len(tail)] + tail, e)
        i += 1
    used.add(cand)
    return cand[0].ljust(8) + cand[1].ljust(3)


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    label = (sys.argv[3] if len(sys.argv) > 3 else "OTR").upper()[:11].ljust(11)
    files = sorted(f for f in os.listdir(src) if os.path.isfile(os.path.join(src, f)))
    if len(files) > ROOT_ENTRIES - 1:
        raise SystemExit("För många filer för rotkatalogen")

    img = bytearray(TOTAL * SECTOR)
    boot = struct.pack("<3s8sHBHBHHBHHHLL", b"\xeb\x3c\x90", b"OTRFLOPY", SECTOR, 1, 1, 2, ROOT_ENTRIES, TOTAL, 0xF0,
                       FAT_SECTORS, 18, 2, 0, 0)
    boot += struct.pack("<BBB4s11s8s", 0, 0, 0x29, b"OTR1", label.encode("ascii"), b"FAT12   ")
    img[: len(boot)] = boot
    img[510:512] = b"\x55\xaa"

    fat = [0] * (CLUSTERS + 2)
    fat[0], fat[1] = 0xFF0, 0xFFF
    root = bytearray(label.encode("ascii") + bytes([0x08]) + bytes(20))
    nxt = 2
    used = set()
    for f in files:
        data = open(os.path.join(src, f), "rb").read()
        need = max(1, (len(data) + SECTOR - 1) // SECTOR) if data else 0
        if nxt - 2 + need > CLUSTERS:
            raise SystemExit("Filerna får inte plats på en 1,44 MB-diskett")
        first = nxt if need else 0
        for i in range(need):
            fat[nxt + i] = nxt + i + 1 if i < need - 1 else 0xFFF
            off = (DATA_START + nxt + i - 2) * SECTOR
            img[off : off + SECTOR] = data[i * SECTOR : (i + 1) * SECTOR].ljust(SECTOR, b"\0")
        nxt += need
        st = os.stat(os.path.join(src, f))
        t = time.localtime(st.st_mtime)
        dtime = (t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec // 2)
        ddate = (max(t.tm_year - 1980, 0) << 9) | (t.tm_mon << 5) | t.tm_mday
        root += short_name(f, used).encode("ascii") + struct.pack("<BBBHHHHHHHL", 0x20, 0, 0, dtime, ddate, ddate, 0,
                                                                  dtime, ddate, first, len(data))

    raw = bytearray()
    for i in range(0, len(fat), 2):
        a = fat[i]
        b = fat[i + 1] if i + 1 < len(fat) else 0
        raw += bytes([a & 0xFF, ((a >> 8) & 0x0F) | ((b & 0x0F) << 4), (b >> 4) & 0xFF])
    raw = raw[: FAT_SECTORS * SECTOR].ljust(FAT_SECTORS * SECTOR, b"\0")
    img[SECTOR : SECTOR + len(raw)] = raw
    img[SECTOR + len(raw) : SECTOR + 2 * len(raw)] = raw
    r0 = (1 + 2 * FAT_SECTORS) * SECTOR
    img[r0 : r0 + len(root)] = root

    with open(out, "wb") as fh:
        fh.write(img)
    print(f"{out}: {len(files)} fil(er), {nxt - 2} av {CLUSTERS} sektorer använda")


if __name__ == "__main__":
    main()
