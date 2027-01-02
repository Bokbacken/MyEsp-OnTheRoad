#!/usr/bin/env python3
"""Builds a FAT16 hard-disk image (MBR + one partition) from a folder, for the pc386 mode (C:).

  python tools/make_hdd_img.py C:\\ESP-OnTheRoad\\games\\PLATFORM platform.img [--size-mb 80]

Only names that fit DOS 8.3 are copied (upper-cased); anything else is listed as skipped.
Copy the image to the SD card's img folder (or a game folder) and name it as img-c in game.ini.
Standard library only.
"""
import argparse
import os
import re
import struct
import sys
import time

SECTOR = 512
HEADS, SPT = 16, 63
ROOT_ENTRIES = 512
NAME83 = re.compile(r"^([^.]{1,8})(?:\.([^.]{0,3}))?$")
BAD = set('"*+,/:;<=>?[\\]|' + "".join(chr(c) for c in range(32)))


def to83(name):
    m = NAME83.match(name)
    if not m or any(c in BAD or c == " " for c in name):
        return None
    base, ext = m.group(1).upper(), (m.group(2) or "").upper()
    return base.ljust(8) + ext.ljust(3)


def dos_time(t):
    lt = time.localtime(max(t, 315532800))
    return ((lt.tm_hour << 11) | (lt.tm_min << 5) | (lt.tm_sec // 2),
            ((lt.tm_year - 1980) << 9) | (lt.tm_mon << 5) | lt.tm_mday)


class Fat16:
    def __init__(self, size_mb, spc):
        total = size_mb * 1024 * 1024 // SECTOR
        cyl = total // (HEADS * SPT)
        total = cyl * HEADS * SPT
        self.total_disk = total
        self.hidden = SPT
        self.psectors = total - self.hidden
        self.spc = spc
        self.reserved = 1
        self.root_sectors = ROOT_ENTRIES * 32 // SECTOR
        clusters = self.psectors // spc
        self.fat_sectors = (clusters * 2 + 4 + SECTOR - 1) // SECTOR
        data_start = self.reserved + 2 * self.fat_sectors + self.root_sectors
        self.clusters = (self.psectors - data_start) // spc
        if not 4085 <= self.clusters <= 65524:
            sys.exit("size/cluster combination does not give FAT16 (%d clusters)" % self.clusters)
        self.data_start = data_start
        self.fat = [0] * (self.clusters + 2)
        self.fat[0], self.fat[1] = 0xFFF8, 0xFFFF
        self.data = bytearray(self.clusters * spc * SECTOR)
        self.root = bytearray(ROOT_ENTRIES * 32)
        self.next_free = 2

    def alloc(self, nbytes):
        cs = self.spc * SECTOR
        n = max(1, (nbytes + cs - 1) // cs)
        if self.next_free + n > self.clusters + 2:
            sys.exit("the image is too small: increase --size-mb")
        first = self.next_free
        for i in range(n):
            self.fat[first + i] = first + i + 1 if i + 1 < n else 0xFFFF
        self.next_free += n
        return first, n

    def write(self, first, payload):
        off = (first - 2) * self.spc * SECTOR
        self.data[off:off + len(payload)] = payload

    @staticmethod
    def entry(n83, attr, cluster, size, mtime):
        t, d = dos_time(mtime)
        return struct.pack("<11sBBBHHHHHHHI", n83.encode("ascii"), attr, 0, 0, t, d, d, 0, t, d, cluster, size)

    def add_dir(self, path, self_cluster, parent_cluster, skipped):
        """Copies a folder; self_cluster 0 = root. Returns the directory's entry bytes (with . and .. for subfolders)."""
        valid = []
        used = set()
        for name in sorted(os.listdir(path)):
            full = os.path.join(path, name)
            n83 = to83(name)
            if n83 is None or n83 in used:
                skipped.append(full)
                continue
            used.add(n83)
            valid.append((n83, full))
        mt = os.path.getmtime(path)
        entries = []
        if self_cluster:
            entries.append(self.entry(".          ", 0x10, self_cluster, 0, mt))
            entries.append(self.entry("..         ", 0x10, parent_cluster, 0, mt))
        for n83, full in valid:
            fmt = os.path.getmtime(full)
            if os.path.isdir(full):
                count = len([n for n in os.listdir(full) if to83(n)]) + 2
                first, _ = self.alloc(count * 32)
                sub = self.add_dir(full, first, self_cluster, skipped)
                self.write(first, sub)
                entries.append(self.entry(n83, 0x10, first, 0, fmt))
            else:
                size = os.path.getsize(full)
                first = 0
                if size:
                    first, _ = self.alloc(size)
                    with open(full, "rb") as f:
                        self.write(first, f.read())
                entries.append(self.entry(n83, 0x20, first, size, fmt))
        return b"".join(entries)

    def build(self, src, skipped):
        blob = self.add_dir(src, 0, 0, skipped)
        if len(blob) > len(self.root):
            sys.exit("too many entries in the root folder")
        self.root[:len(blob)] = blob


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folder")
    ap.add_argument("image")
    ap.add_argument("--size-mb", type=int, default=80)
    ap.add_argument("--cluster-sectors", type=int, default=4, help="sectors per cluster (4 = 2 KB)")
    a = ap.parse_args()
    if not os.path.isdir(a.folder):
        sys.exit("not a folder: " + a.folder)

    fs = Fat16(a.size_mb, a.cluster_sectors)
    skipped = []
    fs.build(a.folder, skipped)

    boot = bytearray(SECTOR)
    boot[0:3] = b"\xEB\x3C\x90"
    boot[3:11] = b"OTRHDD  "
    struct.pack_into("<HBHBHHBHHHII", boot, 11, SECTOR, fs.spc, fs.reserved, 2, ROOT_ENTRIES, 0, 0xF8,
                     fs.fat_sectors, SPT, HEADS, fs.hidden, fs.psectors)
    struct.pack_into("<BBBI11s8s", boot, 36, 0x80, 0, 0x29, 0x4F545248, b"PLATFORM   ", b"FAT16   ")
    boot[510:512] = b"\x55\xAA"

    fat = bytearray()
    for v in fs.fat:
        fat += struct.pack("<H", v)
    fat += bytes(fs.fat_sectors * SECTOR - len(fat))

    part = bytes(boot) + bytes(fat) + bytes(fat) + bytes(fs.root) + bytes(fs.data)
    part += bytes(fs.psectors * SECTOR - len(part))

    mbr = bytearray(SECTOR)

    def chs(lba):
        c, rem = divmod(lba, HEADS * SPT)
        h, s = divmod(rem, SPT)
        return bytes((h, (min(c, 1023) >> 2 & 0xC0) | (s + 1), min(c, 1023) & 0xFF))

    last = fs.total_disk - 1
    mbr[446:462] = b"\x80" + chs(fs.hidden) + b"\x06" + chs(last) + struct.pack("<II", fs.hidden, fs.psectors)
    mbr[510:512] = b"\x55\xAA"

    with open(a.image, "wb") as f:
        f.write(mbr)
        f.write(bytes((fs.hidden - 1) * SECTOR))
        f.write(part)
    used = (fs.next_free - 2) * fs.spc * SECTOR
    print("%s: %d MB, %d KB used of %d KB, %d skipped (not 8.3 names)" %
          (a.image, os.path.getsize(a.image) // (1024 * 1024), used // 1024, fs.clusters * fs.spc * SECTOR // 1024, len(skipped)))
    for s in skipped[:30]:
        print("  skipped:", s)
    if len(skipped) > 30:
        print("  ... and %d more" % (len(skipped) - 30))


if __name__ == "__main__":
    main()
