#!/usr/bin/env python3
"""Ad-hoc sign a 64-bit Mach-O binary for 4 KiB page XNU/AMFI using ldid and emit its SHA-256 CDHash."""
import argparse
import hashlib
import struct
import subprocess
import sys
from pathlib import Path

LC_CODE_SIGNATURE = 0x1d
CS_MAGIC_EMBEDDED_SIGNATURE = 0xfade0cc0
CS_MAGIC_CODEDIRECTORY = 0xfade0c02


def parse_sha256_cdhash(path: Path) -> str:
    data = path.read_bytes()
    magic, = struct.unpack_from('<I', data, 0)
    if magic != 0xfeedfacf:
        raise SystemExit(f'{path}: not a 64-bit Mach-O (magic={magic:#x})')
    ncmds, = struct.unpack_from('<I', data, 16)
    pos = 32
    sig = None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', data, pos)
        if cmd == LC_CODE_SIGNATURE:
            sig = struct.unpack_from('<II', data, pos + 8)
            break
        pos += size
    if not sig:
        raise SystemExit(f'{path}: missing LC_CODE_SIGNATURE after ldid')
    sig_off, _sig_size = sig
    sb_magic, _sb_len, sb_count = struct.unpack_from('>III', data, sig_off)
    if sb_magic != CS_MAGIC_EMBEDDED_SIGNATURE:
        raise SystemExit(f'{path}: bad superblob magic {sb_magic:#x}')

    found = []
    for k in range(sb_count):
        _typ, off = struct.unpack_from('>II', data, sig_off + 12 + 8 * k)
        cd = sig_off + off
        cd_magic, cd_len = struct.unpack_from('>II', data, cd)
        if cd_magic != CS_MAGIC_CODEDIRECTORY:
            continue
        hash_off, ident_off = struct.unpack_from('>II', data, cd + 16)
        n_special, n_code, code_limit = struct.unpack_from('>III', data, cd + 24)
        hash_size, hash_type, _plat, page_log2 = struct.unpack_from('BBBB', data, cd + 36)
        ident = data[cd + ident_off:data.index(b'\0', cd + ident_off)].decode('utf-8', 'replace')
        page_bytes = 1 << page_log2 if page_log2 else code_limit
        cd_bytes = data[cd:cd + cd_len]
        if hash_type == 2:
            if page_bytes != 4096:
                raise SystemExit(f'{path}: expected 4096-byte page size, got {page_bytes}')
            # Verify first and last code slots
            for s in {0, max(0, n_code - 1)}:
                chunk = data[s * 4096:min((s + 1) * 4096, code_limit)]
                actual = hashlib.sha256(chunk).digest()
                expected = data[cd + hash_off + s * hash_size:cd + hash_off + (s + 1) * hash_size]
                if actual != expected:
                    raise SystemExit(f'{path}: page {s} SHA-256 mismatch')
            cdhash = hashlib.sha256(cd_bytes).hexdigest()[:40]
            found.append((ident, cdhash))
    if not found:
        raise SystemExit(f'{path}: no SHA-256 CodeDirectory found')
    return found[0][1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--identifier', required=True)
    ap.add_argument('--entitlements', type=Path)
    ap.add_argument('binary', type=Path)
    args = ap.parse_args()

    cmd = ['ldid', f'-I{args.identifier}']
    if args.entitlements:
        cmd.append(f'-S{args.entitlements}')
    else:
        cmd.append('-S')
    cmd.append(str(args.binary))
    subprocess.run(cmd, check=True)
    cdhash = parse_sha256_cdhash(args.binary)
    print(cdhash)


if __name__ == '__main__':
    main()
