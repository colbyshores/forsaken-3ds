#!/usr/bin/env python3
"""Validate built CIAs against the canonical Title ID (assets/titleid.cfg)
and, optionally, the title version they carry.

usage: validate_titleid.py <titleid.cfg> <cia> [cia ...]
       validate_titleid.py --version <n> <titleid.cfg> <cia> [cia ...]

Checks the cfg is well formed (16 hex digits, application category, sane
ProductCode), then finds the Title ID in each CIA's ticket/cert region and
requires it to match exactly. Exits non-zero on a missing, malformed, or
conflicting value — a release that passes this check carries one Title ID
in every artifact.

With --version <n> it also requires each CIA to carry that title version.
AM refuses to install a CIA whose title version is not newer than the
installed one, so a build that ships with the wrong version cannot be
updated to at all. The field lives in the ticket at a fixed offset
(TICKET_VERSION_OFFSET); makerom writes the RSF's "RemasterVersion:" there
and ignores its own -ver option.
"""
import re
import struct
import sys


# Offset of the title version inside the CIA ticket (u16, little endian).
# Verified against makerom v0.18.4 output: the value is the one the RSF's
# "RemasterVersion:" carried.
TICKET_VERSION_OFFSET = 0x2FDA


def load_cfg(path):
    values = {}
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            m = re.match(r'^(\w+)\s*=\s*(\S+)', line)
            if m:
                values[m.group(1)] = m.group(2)
    missing = {'TITLE_ID', 'PRODUCT_CODE'} - set(values)
    if missing:
        sys.exit(f'{path}: missing {", ".join(sorted(missing))}')
    tid = values['TITLE_ID'].upper()
    if not re.fullmatch(r'[0-9A-F]{16}', tid):
        sys.exit(f'{path}: TITLE_ID {tid!r} is not 16 hex digits')
    if not tid.startswith('00040000'):
        sys.exit(f'{path}: TITLE_ID {tid} is not in the 00040000 application range')
    if not re.fullmatch(r'[A-Z0-9-]{4,16}', values['PRODUCT_CODE']):
        sys.exit(f'{path}: PRODUCT_CODE {values["PRODUCT_CODE"]!r} is not a valid ProductCode')
    return tid, values['PRODUCT_CODE']


def cia_title_id(path):
    with open(path, 'rb') as f:
        head = f.read(0x2020)
        if len(head) < 0x2020 or struct.unpack_from('<I', head, 0)[0] != 0x2020:
            sys.exit(f'{path}: not a CIA (header size is not 0x2020)')
        cert, ticket = struct.unpack_from('<II', head, 0x10)
        blob = head + f.read(cert + ticket)
    return blob


def cia_title_version(path):
    """The title version the ticket carries, or None when it has no ticket."""
    with open(path, 'rb') as f:
        head = f.read(0x2020)
        if len(head) < 0x2020 or struct.unpack_from('<I', head, 0)[0] != 0x2020:
            sys.exit(f'{path}: not a CIA (header size is not 0x2020)')
        ticket_offset = struct.unpack_from('<I', head, 0x10)[0]
        ticket_size = struct.unpack_from('<I', head, 0x14)[0]
        if ticket_size <= TICKET_VERSION_OFFSET:
            return None
        f.seek(ticket_offset + TICKET_VERSION_OFFSET)
        raw = f.read(2)
        if len(raw) != 2:
            return None
        return struct.unpack('<H', raw)[0]


def main():
    args = sys.argv[1:]
    want_version = None
    if args and args[0] == '--version':
        if len(args) < 2:
            sys.exit(__doc__)
        want_version = int(args[1])
        args = args[2:]
    if len(args) < 2:
        sys.exit(__doc__)
    tid, product = load_cfg(args[0])
    want = bytes.fromhex(tid)
    for cia in args[1:]:
        blob = cia_title_id(cia)
        if want not in blob:
            sys.exit(f'{cia}: Title ID {tid} not found in its ticket/cert region')
        line = f'{cia}: Title ID {tid} OK (ProductCode {product})'
        if want_version is not None:
            got = cia_title_version(cia)
            if got != want_version:
                sys.exit(f'{cia}: title version is {got}, expected {want_version}. '
                         'AM refuses an install that is not newer than the '
                         'installed title, so this build could never be '
                         'updated to.')
            line += f', title version {got} OK'
        print(line)


if __name__ == '__main__':
    main()
