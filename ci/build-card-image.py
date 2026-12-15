#!/usr/bin/env python3
"""Build a SD card image completely from scratch.

usage: build-card-image.py QY8.nb0 QY7.nb0 OUTPUT.img [--no-verify]
"""
import argparse
import hashlib
import struct
import sys
from datetime import datetime
MIB = 1 << 20
SECTOR = 512

# ROM info
ROM_SIG = b"ECEC"
ARM_OFFSET = 0x14600000
ARM_SLOT_SIZE = 0x3C00000
ARM_HEADER = 0x200
SH4_BANK_SLOTS = (0x03E00000, 0x04800000)
SH4_BANK_SIZE = 0xA00000
SH4_HEADER = 0x200
ARM_EXCLUDED = {0x30, 0x34, 0x38, 0x3C, 0x84, 0x88, 0x8C}

VER_OFFSET = 0x6000000
VER_INFO = b'QSD-302-100\r\nQSD-357-101\r\n02-149990-00\r\nSDC16-EVEUR\r\n14-06\r\n470516001006'

MPUP_OFFSET = 0x18700C00
MPUP_DATA = bytes.fromhex("4D 50 55 50 00 00 00 00 00 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 50 50 55 50")

# FAT Info
FAT1_PARAMS = dict(oem=b"mkfs.fat", spc=1, reserved=32, nfats=2, media=0xF8,
                   spt=63, heads=255, drive=0x80, volume_id=0x39B79BCF,
                   label=b"LEAFSDTOOLS", fs_trim=32)
FAT2_PARAMS = dict(FAT1_PARAMS, volume_id=0x39B79BD0)

DISK_SIGNATURE = 0x64987F6E
FAT1_MIB = 406           # FAT1 slot starts here (+ PART1_LBA_SKEW sectors)
FAT1_SIZE_MIB = 512
FAT2_SIZE_MIB = 33
PART1_LBA_SKEW = 1       # the CLARION ID sector shifts FAT1 by one sector


def u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


# Blob things
def arm_checksum(data, length):
    total = sum(u32(data, o) for o in range(0, 0x90, 4)
                if o not in ARM_EXCLUDED)
    total += sum(struct.unpack_from("<%dI" % ((length - 0x90) // 4),
                                    data, 0x90))
    return total & 0xFFFFFFFF


def sh4_checksum(data, length):
    total = 0
    for o in range(0, length & ~3, 4):
        if 0x30 <= o < 0x36 or 0x84 <= o < 0x8C:
            continue
        total += u32(data, o)
    return total & 0xFFFFFFFF


def load_blob(path, label, header_size, slot_size, sum_fn, verify):
    """Return (preamble_or_None, rom_image) after sanity checks."""
    with open(path, "rb") as f:
        data = f.read()
    if data[0x40:0x44] == ROM_SIG:
        preamble, img = None, data
    elif data[header_size + 0x40:header_size + 0x44] == ROM_SIG:
        preamble, img = data[:header_size], data[header_size:]
    else:
        raise ValueError("%s: no ECEC signature at 0x40 or 0x%x"
                         % (label, header_size + 0x40))
    if img[0x80:0x84] != b"SUM4":
        raise ValueError("%s: SUM4 marker missing at 0x80" % label)
    length = u32(img, 0x32)
    if length != u32(img, 0x88):
        raise ValueError("%s: ROM length fields at 0x32/0x88 disagree" % label)
    if length > len(img):
        raise ValueError("%s: file is shorter than its ROM length (0x%x)"
                         % (label, length))
    if header_size + length > slot_size:
        raise ValueError("%s: ROM (0x%x bytes) does not fit its slot"
                         % (label, length))
    img = img[:length]
    if verify and sum_fn(img, length) != u32(img, 0x84):
        raise ValueError("%s: SUM4 checksum mismatch (use --no-verify to "
                         "inject anyway)" % label)
    return preamble, img


def make_slot(preamble, img, header_size):
    pre = bytearray(preamble if preamble is not None
                    else b"\xFF" * header_size)
    struct.pack_into("<I", pre, 0, len(img))   # slot[0] = ROM length
    return bytes(pre) + img


# Partitioning
def partition_layout():
    per_mib = MIB // SECTOR
    fat1 = (FAT1_MIB * per_mib + PART1_LBA_SKEW,
            FAT1_SIZE_MIB * per_mib - PART1_LBA_SKEW)
    fat2 = ((FAT1_MIB + FAT1_SIZE_MIB) * per_mib, FAT2_SIZE_MIB * per_mib)
    return fat1, fat2


def chs(lba):
    cyl, head, sec = lba // (255 * 63), (lba // 63) % 255, lba % 63 + 1
    if cyl > 1023:
        return bytes((0xFE, 0xFF, 0xFF))
    return bytes((head, sec | ((cyl >> 8) & 3) << 6, cyl & 0xFF))


def mbr_entry(lba, sectors, ptype=0x0C):
    start, end = (chs(lba), chs(lba + sectors - 1))
    return (b"\x00" + start + bytes((ptype,)) + end
            + struct.pack("<II", lba, sectors))


def build_header():
    """Return (two header sectors, FAT1 (lba, sectors), FAT2 (lba, sectors))."""
    p1, p2 = partition_layout()
    e1 = mbr_entry(p1[0], p1[1])
    e2 = mbr_entry(p2[0], p2[1])
    s0, s1 = bytearray(SECTOR), bytearray(SECTOR)
    s1[0:10] = b"CLARION ID"
    for sector, entries in ((s0, [e1]), (s1, [e1, e2])):
        struct.pack_into("<I", sector, 0x1B8, DISK_SIGNATURE)
        sector[0x1BE:0x1FE] = b"".join(entries).ljust(64, b"\0")
        sector[0x1FE:0x200] = b"\x55\xAA"
    return bytes(s0 + s1), p1, p2


def fat32_geometry(total, spc, reserved, nfats):
    fat = 1
    while True:
        clusters = (total - reserved - nfats * fat) // spc
        if fat * (SECTOR // 4) >= clusters + 2:
            return fat, clusters
        fat += 1

def fat_timestamp(dt=None):
    """Return (fat_time, fat_date) 16-bit values for FAT directory entries."""
    if dt is None:
        dt = datetime.now()
    year = max(1980, min(2107, dt.year))
    fat_time = ((dt.hour & 0x1F) << 11) | ((dt.minute & 0x3F) << 5) | ((dt.second // 2) & 0x1F)
    fat_date = (((year - 1980) & 0x7F) << 9) | ((dt.month & 0x0F) << 5) | (dt.day & 0x1F)
    return fat_time, fat_date

def format_fat32(out, offset, part_sectors, hidden, p):
    total = part_sectors - p["fs_trim"]
    fat_sz, clusters = fat32_geometry(total, p["spc"], p["reserved"],
                                      p["nfats"])
    if clusters < 65525:
        raise ValueError("partition too small for FAT32 (%d clusters)"
                         % clusters)
    b = bytearray(SECTOR)
    b[0:3] = b"\xEB\x58\x90"
    b[3:11] = p["oem"].ljust(8)
    struct.pack_into("<HBHBHHBHHHII", b, 11, SECTOR, p["spc"], p["reserved"],
                     p["nfats"], 0, 0, p["media"], 0, p["spt"], p["heads"],
                     hidden, total)
    struct.pack_into("<IHHIHH", b, 36, fat_sz, 0, 0, 2, 1, 6)
    struct.pack_into("<BBBI", b, 64, p["drive"], 0, 0x29, p["volume_id"])
    b[71:82] = p["label"].ljust(11)
    b[82:90] = b"FAT32   "
    b[510:512] = b"\x55\xAA"            # no boot code (not a bootable volume)

    info = bytearray(SECTOR)
    info[0:4] = b"RRaA"
    struct.pack_into("<4sII", info, 484, b"rrAa", clusters - 1, 2)
    info[508:512] = b"\x00\x00\x55\xAA"

    for sec, data in ((0, b), (1, info), (6, b), (7, info)):
        out.seek(offset + sec * SECTOR)
        out.write(data)

    fat_head = struct.pack("<III", 0x0FFFFF00 | p["media"], 0x0FFFFFFF,
                           0x0FFFFFF8)
    for n in range(p["nfats"]):
        out.seek(offset + (p["reserved"] + n * fat_sz) * SECTOR)
        out.write(fat_head)

    label_time, label_date = fat_timestamp()
    entry = bytearray(32)
    entry[0:11] = p["label"].ljust(11)
    entry[11] = 0x08
    struct.pack_into("<HHHHHHHI", entry, 14, label_time, label_date,
                     label_date, 0, label_time, label_date, 0,
                     0)
    out.seek(offset + (p["reserved"] + p["nfats"] * fat_sz) * SECTOR)
    out.write(entry)
    return total, fat_sz, clusters


def fill_ff(out, count):
    block = b"\xFF" * MIB
    out.seek(0)
    while count:
        n = min(MIB, count)
        out.write(block[:n])
        count -= n


def build(arm_path, sh4_path, out_path, verify=True):
    header, (fat1_lba, fat1_sectors), (fat2_lba, fat2_sectors) = \
        build_header()
    arm_pre, arm_img = load_blob(arm_path, "ARM blob", ARM_HEADER,
                                 ARM_SLOT_SIZE, arm_checksum, verify)
    sh4_pre, sh4_img = load_blob(sh4_path, "SH4 blob", SH4_HEADER,
                                 SH4_BANK_SIZE, sh4_checksum, verify)
    arm_slot = make_slot(arm_pre, arm_img, ARM_HEADER)
    sh4_slot = make_slot(sh4_pre, sh4_img, SH4_HEADER)

    fat1_off = fat1_lba * SECTOR
    fat2_off = fat2_lba * SECTOR
    end_bytes = fat2_off + fat2_sectors * SECTOR
    code_end = max(ARM_OFFSET + ARM_SLOT_SIZE,
                   SH4_BANK_SLOTS[-1] + SH4_BANK_SIZE)
    if code_end > fat1_off:
        raise ValueError("ROM slots (end 0x%x) overlap FAT1 (start 0x%x)"
                         % (code_end, fat1_off))
    if fat1_off + fat1_sectors * SECTOR > fat2_off:
        raise ValueError("partition table: FAT1 overlaps FAT2")

    with open(out_path, "wb") as out:
        fill_ff(out, fat1_off)
        out.truncate(end_bytes) # FAT areas default to zeros
        out.seek(0)
        out.write(header)
        out.seek(ARM_OFFSET)
        out.write(arm_slot)
        for off in SH4_BANK_SLOTS:
            out.seek(off)
            out.write(sh4_slot)
        t1 = format_fat32(out, fat1_off, fat1_sectors, fat1_lba, FAT1_PARAMS)
        t2 = format_fat32(out, fat2_off, fat2_sectors, fat2_lba, FAT2_PARAMS)
        out.seek(VER_OFFSET)
        out.write(VER_INFO)
        out.seek(MPUP_OFFSET)
        out.write(b'\x00'*1024)
        out.seek(MPUP_OFFSET)
        out.write(MPUP_DATA)
        out.seek(MPUP_OFFSET+512)
        out.write(MPUP_DATA)

    print("ARM slot @0x%08x: ROM length 0x%x" % (ARM_OFFSET, len(arm_img)))
    for off in SH4_BANK_SLOTS:
        print("SH4 bank @0x%08x: ROM length 0x%x" % (off, len(sh4_img)))
    print("FAT1: LBA %d (0x%x) sectors %d, fs=%d, FAT=%d, clusters=%d"
          % ((fat1_lba, fat1_off, fat1_sectors) + t1))
    print("FAT2: LBA %d (0x%x) sectors %d, fs=%d, FAT=%d, clusters=%d"
          % ((fat2_lba, fat2_off, fat2_sectors) + t2))
    print("image size:", end_bytes, "bytes")
    digest = hashlib.sha256()
    with open(out_path, "rb") as f:
        for block in iter(lambda: f.read(MIB), b""):
            digest.update(block)
    print("image sha256:", digest.hexdigest())


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("arm_nk", help="QY8.nb0")
    ap.add_argument("sh4_nk", help="QY7.nb0")
    ap.add_argument("output", help="output image")
    ap.add_argument("--no-verify", action="store_true",
                    help="skip the SUM4 checksum check on the blobs")
    a = ap.parse_args()
    build(a.arm_nk, a.sh4_nk, a.output, not a.no_verify)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, IndexError, struct.error, OSError) as error:
        raise SystemExit("build-card-image: " + str(error))