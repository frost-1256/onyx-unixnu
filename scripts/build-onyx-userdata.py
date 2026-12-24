#!/usr/bin/env python3
"""Fetch iOS 16.7.16 (20H392) OS + Cryptex1,SystemOS DMGs (if needed) and build SHNGROOT userdata image for onyx microSD.

Output:
  /home/spring/onyx-unixnu/out/userdata-root-20H392.img  (raw SHNGROOT image for microSD partition 2 at LBA 526336)
  /home/spring/onyx-unixnu/out/userdata-root-20H392.json (manifest report)

Uses UniXNU's pure-Python HTTP Range IPSW fetcher + UDIF decoder (no macOS / no root required).
"""
import contextlib
import hashlib
import json
from pathlib import Path
import struct
import sys
import tomllib
from types import SimpleNamespace

ROOT = Path('/home/spring/onyx-unixnu')
TREE = ROOT / 'xnu-build'
OUT = ROOT / 'out'
sys.path.insert(0, str(TREE / 'scripts'))
from unixnu import udif
from unixnu.ipsw import Ipsw

MIB = 1 << 20


def main():
    board = tomllib.loads((TREE / 'board.toml').read_text())
    local_ipsw = sys.argv[1] if len(sys.argv) > 1 else None
    ctx = SimpleNamespace(
        board=board,
        args=SimpleNamespace(ipsw=local_ipsw),
        out_root=TREE / 'out',
        work=OUT / 'userdata-work',
        tree=TREE,
        option=lambda *a: None,
        option_text=lambda key, env=None: local_ipsw if key == 'ipsw' else None,
    )
    source = Ipsw(ctx)
    windows = [
        ('OS', 'OS'),
        ('SystemOS', 'Cryptex1,SystemOS'),
    ]
    sources = []
    for name, comp in windows:
        print(f'=== Fetching/verifying {name} ({comp}) ===', flush=True)
        dmg = source.disk_image(comp)
        sources.append((name, dmg))

    layout = []
    cursor = MIB
    for name, dmg in sources:
        size = udif.Image(dmg).size
        layout.append((name, cursor, size))
        print(f'  {name}: {dmg.name} -> raw {size} bytes ({size / (1024**3):.2f} GiB) at offset {cursor:#x}', flush=True)
        cursor += (size + MIB - 1) // MIB * MIB

    total = cursor
    OUT.mkdir(parents=True, exist_ok=True)
    image = OUT / 'userdata-root-20H392.img'
    report = OUT / 'userdata-root-20H392.json'
    print(f'=== Writing SHNGROOT image: {image} ({total / (1024**3):.2f} GiB) ===', flush=True)

    entries = []
    with image.open('wb') as target:
        target.truncate(total)
        for (name, offset, size), (_, dmg) in zip(layout, sources):
            digest = hashlib.sha256()
            target.seek(offset)
            done = 0
            last_pct = -1
            with contextlib.closing(udif.Image(dmg).blocks()) as blocks:
                for data in blocks:
                    digest.update(data)
                    target.write(data)
                    done += len(data)
                    pct = int((done * 100) // size)
                    if pct >= last_pct + 10:
                        last_pct = pct
                        print(f'  [{name}] {pct}% ({done >> 20}/{size >> 20} MiB)', flush=True)
            if done != size:
                raise SystemExit(f'{dmg.name}: decoded {done} bytes, expected {size}')
            entries.append((name, offset, size, digest.digest()))
            print(f'  [{name}] DONE sha256={digest.hexdigest()}', flush=True)

        header = bytearray(4096)
        header[0:8] = b'SHNGROOT'
        struct.pack_into('<IIQ', header, 8, 1, len(entries), total)
        for index, (name, offset, size, digest) in enumerate(entries):
            struct.pack_into('<32sQQII32s40s', header, 24 + 128 * index,
                             name.encode(), offset, size, 512, 1, digest, bytes(40))
        header[4064:4096] = hashlib.sha256(bytes(header[:4064])).digest()
        target.seek(0)
        target.write(header)

    meta = {
        'image': str(image),
        'image_bytes': total,
        'manifest_sha256': hashlib.sha256(bytes(header)).hexdigest(),
        'windows': [{'name': n, 'offset': o, 'size': s, 'sha256': d.hex()} for n, o, s, d in entries],
    }
    report.write_text(json.dumps(meta, indent=2) + '\n')
    print(f'PASS: SHNGROOT ready at {image} ({total / (1024**3):.2f} GiB)', flush=True)


if __name__ == '__main__':
    main()
