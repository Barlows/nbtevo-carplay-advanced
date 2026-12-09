#!/usr/bin/env python3
"""Derive the CCarPlayActivity display-state word of an HmiMain3D (the kFsCode entry).

The HMI is a fixed-address ARM ELF with RTTI: the typeinfo name "16CCarPlayActivity" sits in .rodata, the
typeinfo points at it, and the vtable points back at the typeinfo. For 1607 / 1703 Build 79 that state is
vtable slot 18, a four-instruction getter (push {fp,lr}; mov r0, #1; add fp,sp,#4; pop {fp,pc}); the patch
changes the literal 1 to 2. This checks the whole chain and prints the Word line for src/cpm.cpp.

    python3 tools/fs_code.py /path/to/HmiMain3D            # slot 18
    python3 tools/fs_code.py /path/to/HmiMain3D --list     # every constant getter in the vtable

Exit 0 when the chain verifies, 3 when it does not (nothing is written anywhere).
"""
import argparse
import hashlib
import struct
import sys

NAME = b'16CCarPlayActivity\0'
# push {fp,lr} / pop {fp,pc} / add fp,sp,#4 from the tiny getters, and mov r0,#<n> / mov r0,#0
PUSH, ADD_FP, POP = 0xE92D4800, 0xE28DB004, 0xE8BD8800


def sections(data):
    e_shoff = struct.unpack_from('<I', data, 0x20)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHH', data, 0x2E)
    sh = lambda i: struct.unpack_from('<IIIIIIIIII', data, e_shoff + i * e_shentsize)
    strtab_off = sh(e_shstrndx)[4]
    out = []
    for i in range(e_shnum):
        name_off, stype, flags, addr, off, size = sh(i)[:6]
        end = data.index(b'\0', strtab_off + name_off)
        name = data[strtab_off + name_off:end].decode()
        if stype != 8 and addr and size:  # not NOBITS
            out.append((name, addr, off, size))
    return out


class Elf:
    def __init__(self, data):
        self.data = data
        self.secs = sections(data)
        self.text = next(s for s in self.secs if s[0] == '.text')

    def va_to_off(self, va):
        for _, sva, soff, size in self.secs:
            if sva <= va < sva + size:
                return soff + (va - sva)
        return None

    def off_to_va(self, off, names=None):
        for name, sva, soff, size in self.secs:
            if names and name not in names:
                continue
            if soff <= off < soff + size:
                return sva + (off - soff)
        return None

    def words(self, va, n=1):
        off = self.va_to_off(va)
        if off is None:
            return None
        return list(struct.unpack_from('<%dI' % n, self.data, off))

    def ptr_sites(self, value, names=None):
        out, start, pat = [], 0, struct.pack('<I', value)
        while True:
            i = self.data.find(pat, start)
            if i < 0:
                return out
            start = i + 1
            if i % 4:
                continue
            va = self.off_to_va(i, names)
            if va is not None:
                out.append(va)

    def in_text(self, va):
        return self.text[1] <= va < self.text[1] + self.text[3]


def getter(elf, fn):
    """The constant a four-instruction getter at fn returns, or None."""
    w = elf.words(fn, 4)
    if not w or w[0] != PUSH or w[2] != ADD_FP or w[3] != POP:
        return None
    if (w[1] & 0xFFFFF000) != 0xE3A00000:  # mov r0, #<imm12>
        return None
    return w[1] & 0xFFF, w[1]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('hmi', help='the plain HmiMain3D (ELF32 little-endian ARM)')
    ap.add_argument('--slot', type=int, default=18, help='vtable slot (default 18)')
    ap.add_argument('--list', action='store_true', help='list every constant getter in the primary vtable')
    a = ap.parse_args()

    data = open(a.hmi, 'rb').read()
    if data[:5] != b'\x7fELF\x01':
        print('not a little-endian ELF32 file', file=sys.stderr)
        return 3
    elf = Elf(data)
    print('file   %s  %d bytes  sha256 %s' % (a.hmi, len(data), hashlib.sha256(data).hexdigest()))

    pos = data.find(NAME)
    if pos < 0:
        print('no %r in the file' % NAME.decode().rstrip('\0'), file=sys.stderr)
        return 3
    name_va = elf.off_to_va(pos)
    print('name   %#010x' % name_va)

    tis = [p - 4 for p in elf.ptr_sites(name_va)]  # [vtable][name *]: the name pointer is the second word
    if len(tis) != 1:
        print('expected one typeinfo for that name, found %d' % len(tis), file=sys.stderr)
        return 3
    ti = tis[0]
    print('typeinfo %#010x' % ti)

    vts = [p - 4 for p in elf.ptr_sites(ti)]  # [offset-to-top][typeinfo *]
    vts = [v for v in vts if elf.words(v, 1) and elf.words(v, 1)[0] == 0]  # the primary vtable
    if len(vts) != 1:
        print('expected one primary vtable for that typeinfo, found %d' % len(vts), file=sys.stderr)
        return 3
    vt = vts[0]
    slots = []
    addr = vt + 8
    while elf.in_text(elf.words(addr, 1)[0] if elf.words(addr, 1) else 0):
        slots.append(elf.words(addr, 1)[0])
        addr += 4
    print('vtable %#010x  %d slots' % (vt, len(slots)))

    if a.list:
        for i, fn in enumerate(slots):
            g = getter(elf, fn)
            if g:
                print('  slot %-3d %#010x  mov r0, #%d' % (i, fn, g[0]))
        return 0

    if a.slot >= len(slots):
        print('slot %d does not exist' % a.slot, file=sys.stderr)
        return 3
    fn = slots[a.slot]
    g = getter(elf, fn)
    print('\nslot %d -> %#010x' % (a.slot, fn))
    for i, w in enumerate(elf.words(fn, 4)):
        print('  %#010x  %08x' % (fn + 4 * i, w))
    if not g:
        print('the function is not the four-instruction constant getter; --list shows the ones in the vtable',
              file=sys.stderr)
        return 3
    value, word = g
    if value != 1:
        print('slot %d returns %d, not 1: not the state this patch makes 2' % (a.slot, value), file=sys.stderr)
        return 3
    print('\nword %#x  %08x -> %08x' % (fn + 4, word, 0xE3A00002))
    print('  { %#x, 0x%08x, 0x%08x },  // CCarPlayActivity slot %d: mov r0, #1 -> mov r0, #2' %
          (fn + 4, word, 0xE3A00002, a.slot))
    return 0


if __name__ == '__main__':
    sys.exit(main())
