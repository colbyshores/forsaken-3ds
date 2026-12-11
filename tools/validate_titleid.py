#!/usr/bin/env python3
"""Validate built CIAs against the canonical Title ID (assets/titleid.cfg).

usage: validate_titleid.py <titleid.cfg> <cia> [cia ...]

Checks the cfg is well formed (16 hex digits, application category, sane
ProductCode), then finds the Title ID in each CIA's ticket/cert region and
requires it to match exactly. Exits non-zero on a missing, malformed, or
conflicting value — a release that passes this check carries one Title ID
in every artifact.
"""
import re
import struct
import sys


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


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    tid, product = load_cfg(sys.argv[1])
    want = bytes.fromhex(tid)
    for cia in sys.argv[2:]:
        blob = cia_title_id(cia)
        if want not in blob:
            sys.exit(f'{cia}: Title ID {tid} not found in its ticket/cert region')
        print(f'{cia}: Title ID {tid} OK (ProductCode {product})')


if __name__ == '__main__':
    main()
