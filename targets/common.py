"""Shared helpers for the per-target build definitions.

A target module (targets/type_d.py, targets/type_e.py, ...) supplies the base image, the addresses
and the patch/hook sets; this file has only the mechanics every target needs.
"""
import hashlib
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def die(msg):
    print("ERROR: " + msg, file=sys.stderr)
    sys.exit(1)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def parse_elf(path):
    """Return (placed, syms) from the linked mod ELF.

    placed is [(section_name, vaddr, bytes)] for .text/.rodata/.data; syms maps symbol name -> value.
    """
    d = open(path, "rb").read()
    e_shoff, = struct.unpack_from("<I", d, 0x20)
    shent, shnum, shstr = struct.unpack_from("<HHH", d, 0x2e)
    secs = []
    for i in range(shnum):
        nm, typ, fl, addr, off, sz, lk, inf, al, ent = struct.unpack_from("<IIIIIIIIII", d, e_shoff + i * shent)
        secs.append(dict(nm=nm, typ=typ, addr=addr, off=off, sz=sz, lk=lk, ent=ent))
    shs = secs[shstr]

    def name(s):
        e = d.find(b"\0", shs["off"] + s["nm"])
        return d[shs["off"] + s["nm"]:e].decode()

    byname = {name(s): s for s in secs}
    placed = []
    for nm in (".text", ".rodata", ".data"):
        s = byname.get(nm)
        if s and s["sz"] > 0:
            placed.append((nm, s["addr"], d[s["off"]:s["off"] + s["sz"]]))
    symt = next(s for s in secs if s["typ"] == 2)
    strt = secs[symt["lk"]]
    syms = {}
    for i in range(symt["sz"] // symt["ent"]):
        st_name, st_val, st_sz, info, oth, shndx = struct.unpack_from("<IIIBBH", d, symt["off"] + i * symt["ent"])
        e = d.find(b"\0", strt["off"] + st_name)
        syms[d[strt["off"] + st_name:e].decode()] = st_val
    return placed, syms


def word(img, off):
    return struct.unpack_from("<I", img, off)[0]


def patch(img, off, expect, new, what):
    cur = word(img, off)
    if cur != expect:
        die(f"{what} @0x{0x80000000 + off:08x}: expected 0x{expect:08x}, found 0x{cur:08x} -- wrong base?")
    struct.pack_into("<I", img, off, new)


def jal(target):
    return 0x0c000000 | ((target >> 2) & 0x03FFFFFF)


def j(target):
    return 0x08000000 | ((target >> 2) & 0x03FFFFFF)


def splice(img, placed, scratch_base):
    """Place the linked sections at their VMA file offsets and return the end address.

    The target's free-space map is the contract: every byte we overwrite must be unused. The existing
    D target uses one contiguous hole; a future target can place .text/.rodata in different holes.
    """
    for nm, addr, body in placed:
        off = addr & 0xFFFFFF
        if any(img[off:off + len(body)]):
            die(f"{nm} placement 0x{off:06x} is not free in the base")
        img[off:off + len(body)] = body
        print(f"placed {nm}: {len(body)} bytes @ 0x{addr:08x}")
    code_end = max(addr + len(body) for nm, addr, body in placed)
    if scratch_base is not None and code_end > scratch_base:
        die(f"code+rodata end 0x{code_end:08x} overran the scratch base 0x{scratch_base:08x} -- move scratch up")
    if scratch_base is not None:
        print(f"code+rodata end 0x{code_end:08x} ({scratch_base - code_end} B headroom below scratch)")
    return code_end


def audit_k0k1(placed):
    """Reject any spliced instruction that uses $k0/$k1 (an interrupt clobbers them)."""
    def k_regs(w):
        op = w >> 26
        if op in (2, 3):                                   # j / jal: bits 0..25 are an address
            return ()
        rs, rt, rd = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
        return (rs, rt, rd) if op == 0 else (rs, rt)

    bad = [(addr + i, word(body, i)) for nm, addr, body in placed if nm == ".text"
           for i in range(0, len(body) - 3, 4) if any(r in (26, 27) for r in k_regs(word(body, i)))]
    if bad:
        die("$k0/$k1 used in spliced code (an interrupt will clobber it):\n" +
            "\n".join(f"    0x{a:08x}: 0x{w:08x}" for a, w in bad[:10]))
    print(f"k0/k1 audit: clean ({sum(len(b) // 4 for n, _, b in placed if n == '.text')} instructions)")


def apply_jpeg_slot(img, off, slot_size, jpg, what):
    """Zero-fill a start-up JPEG slot and write jpg into it."""
    if len(jpg) > slot_size:
        die(f"{what}: JPEG is {len(jpg)} bytes, slot is {slot_size}")
    img[off:off + slot_size] = bytes(slot_size)
    img[off:off + len(jpg)] = jpg
    return len(jpg)
