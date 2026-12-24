#!/usr/bin/env python3
"""Generate the Apple-format Device Tree (ADT) for Amazon Fire HD 8 (2020, onyx, MT8168).

Hardware parameters verified against amazon-onyx TRM (docs/HARDWARE_SPEC.md):
  - 4x ARM Cortex-A53 (ARMv8.0-A, Affinity0 MPIDR 0, 1, 2, 3), PSCIv1.0 SMC
  - GICv3 Distributor 0x0C000000 (0x10000), Redistributor 0x0C080000 (0x80000, stride 0x20000)
  - ARMv8 Generic Timer 13 MHz (13000000 Hz)
  - DRAM 2 GiB @ 0x40000000..0xBFFFFFFF (contiguous 1.5 GiB XNU window in 0x54630000..0xB4E00000)
  - Mali-G52 MC1 GPU @ 0x13040000 (0x4000)
  - GOP / OVL0 800x1280 ARGB8888 display
"""
from pathlib import Path
import argparse
import os
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]

DRAM_BASE = 0x40000000
ARMIO_BASE = 0x0C000000
GIC_DIST = 0x0C000000
GIC_DIST_SIZE = 0x10000
GIC_REDIST = 0x0C080000
GIC_REDIST_SIZE = 0x80000
TIMEBASE = 13000000


def node(name, properties=(), children=()):
    properties = [('name', name.encode() + b'\0'), *properties]
    result = struct.pack('<II', len(properties), len(children))
    for key, data in properties:
        result += struct.pack('<32sI', key.encode(), len(data))
        result += data + bytes(-len(data) % 4)
    return result + b''.join(children)


def empty_nvram_proxy():
    def header(name, size):
        raw = bytearray(struct.pack('<BBH12s', 0x70, 0, size // 16, name))
        checksum = sum(raw)
        while checksum > 255:
            checksum = (checksum & 255) + (checksum >> 8)
        raw[1] = checksum
        return raw

    image = bytearray(8192)
    image[:16] = header(b'nvram', 32)
    image[32:48] = header(b'common', 16 + 2048)
    free_at = 32 + 16 + 2048
    image[free_at:free_at + 16] = header(b'free', len(image) - free_at)
    struct.pack_into('<I', image, 16, zlib.adler32(image[20:]))
    return [
        ('nvram-bank-size', struct.pack('<I', len(image))),
        ('nvram-bank-count', struct.pack('<I', 1)),
        ('nvram-current-bank', struct.pack('<I', 0)),
        ('nvram-proxy-data', bytes(image)),
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'build/onyx/boot/kernel.macho.adt')
    parser.add_argument('--dram-size', type=lambda v: int(v, 0), default=0x80000000)
    parser.add_argument('--owned-memory-size', type=lambda v: int(v, 0), default=0x60000000)
    parser.add_argument('--owned-memory-excluded-ranges', type=lambda v: int(v, 0), default=None)
    parser.add_argument('--root-match-volume-uuid', default=None)
    parser.add_argument('--unique-chip-id', type=lambda v: int(v, 16), default=None)
    parser.add_argument('--chip-id', type=lambda v: int(v, 16), default=None)
    parser.add_argument('--ipad-identity', action='store_true')
    parser.add_argument('--iphone-identity', action='store_true')
    parser.add_argument('--product-id', default='fd079b298144a7deb4d7c87fef3eb474d8f0e7eb')
    parser.add_argument('--cpu-regs', default='0,1,2,3')
    parser.add_argument('--psci-method', choices=['smc', 'hvc'], default='smc')
    parser.add_argument('--packed-data-ramdisk', action='store_true')
    parser.add_argument('--data-ramdisk', action='store_true')
    parser.add_argument('--persistent-data', action='store_true')
    parser.add_argument('--trust-cache', action='store_true')
    parser.add_argument('--gpu-addon', action='store_true')
    parser.add_argument('--text-fixup', action='append', default=[])
    args = parser.parse_args()

    if (args.unique_chip_id is None) != (args.chip_id is None):
        parser.error('--unique-chip-id and --chip-id must be supplied together')
    if args.owned_memory_size is not None and (
            not 0x10000000 <= args.owned_memory_size <= 0x80000000
            or args.owned_memory_size % 0x200000):
        parser.error('Owned memory must be 256 MiB to 2 GiB, aligned to 2 MiB')

    cpu_regs = [int(value, 0) for value in args.cpu_regs.split(',')]
    if not cpu_regs or cpu_regs[0] != 0 or len(set(cpu_regs)) != len(cpu_regs) or len(cpu_regs) > 4:
        parser.error('--cpu-regs: up to four distinct Affinity0 cores (0..3), boot CPU 0 first')

    # MT8168: 4x homogeneous Cortex-A53 cores in a single SMP cluster (Affinity0 0..3)
    cpus = [
        node(f'cpu{index}', [
            ('state', b'running\0' if index == 0 else b'waiting\0'),
            ('reg', struct.pack('<I', reg)),
            ('device_type', b'cpu\0'),
            ('compatible', b'arm,cortex-a53\0'),
            ('timebase-frequency', struct.pack('<I', TIMEBASE)),
        ])
        for index, reg in enumerate(cpu_regs)
    ]

    apple_identity = args.ipad_identity or args.iphone_identity
    root_model = b'iPhone10,6\0' if args.iphone_identity else (b'iPad7,1\0' if args.ipad_identity else b'onyx-first-boot\0')
    root_target = b'D221\0' if args.iphone_identity else (b'J120\0' if args.ipad_identity else None)
    root_compat = (
        b'D221AP\0amazon,onyx\0mediatek,mt8168\0' if args.iphone_identity
        else (b'J120AP\0amazon,onyx\0mediatek,mt8168\0' if args.ipad_identity else b'amazon,onyx\0mediatek,mt8168\0')
    )
    display_scale = 2

    tree = node('device-tree', [
        ('model', root_model),
        *([('target-type', root_target)] if root_target is not None else []),
        ('compatible', root_compat),
        ('display-scale', struct.pack('<I', display_scale)),
        ('display-rotation', struct.pack('<I', 0)),
        ('#address-cells', struct.pack('<I', 2)),
        ('#size-cells', struct.pack('<I', 2)),
    ], [
        node('chosen', [
            ('random-seed', os.urandom(64)),
            *([('unique-chip-id', struct.pack('<Q', args.unique_chip_id)),
               ('chip-id', struct.pack('<I', args.chip_id))]
              if args.unique_chip_id is not None else []),
            ('osenvironment', b'main\0'),
            ('mac-address-wifi0', bytes.fromhex('020081680001')),
            ('mac-address-bluetooth0', bytes.fromhex('020081680002')),
            *([('certificate-production-status', struct.pack('<I', 0)),
               ('effective-production-status-ap', struct.pack('<I', 0)),
               ('certificate-security-mode', struct.pack('<I', 1)),
               ('effective-security-mode-sep', struct.pack('<I', 1)),
               ('effective-security-mode-ap', struct.pack('<I', 1)),
               ('mix-n-match-prevention-status', struct.pack('<I', 0)),
               ('security-domain', struct.pack('<I', 1)),
               ('board-id', struct.pack('<I', 14)),
               ('chip-epoch', struct.pack('<I', 1)),
               ('boot-manifest-hash', bytes(48))]
              if apple_identity else []),
            *([('ephemeral-storage', struct.pack('<I', 1))]
              if (args.data_ramdisk or args.packed_data_ramdisk) and not args.persistent_data else []),
            *([('darwinboot-memory-size', struct.pack('<Q', args.owned_memory_size))]
              if args.owned_memory_size else []),
            *([('darwinboot-memory-excluded', bytes(16 * args.owned_memory_excluded_ranges))]
              if args.owned_memory_excluded_ranges else []),
            ('dram-base', struct.pack('<Q', DRAM_BASE)),
            ('dram-size', struct.pack('<Q', args.dram_size)),
            ('crypto-hash-method', b'sha2-384\0'),
            *([('root-matching', ('<dict><key>IOProviderClass</key><string>IOMedia</string>'
                                  '<key>IOPropertyMatch</key><dict><key>UUID</key><string>' +
                                  args.root_match_volume_uuid.upper() + '</string></dict></dict>\0').encode())]
              if args.root_match_volume_uuid else []),
            ('amfi-only-platform-code', struct.pack('<I', 1)),
            *([('text-fixups', b''.join(f.encode() + b'\0' for f in args.text_fixup))]
              if args.text_fixup else []),
            *empty_nvram_proxy(),
        ], [
            node('memory-map',
                 ([('PackedRAMDisk' if args.packed_data_ramdisk else 'RAMDisk', bytes(16))]
                  if (args.data_ramdisk or args.packed_data_ramdisk) else []) +
                 ([('TrustCache', bytes(16))] if args.trust_cache else []) +
                 ([('GpuAddon', bytes(16))] if args.gpu_addon else [])),
            node('manifest-properties', [('BNCH', bytes(48))]),
        ]),
        node('cpus', children=cpus),
        *([node('psci', [('compatible', b'arm,psci-1.0\0'), ('method', args.psci_method.encode() + b'\0')])]
          if len(cpus) > 1 else []),
        # 2 GiB target -> 20480 vnodes (reclaims ~8-10 MiB wired zone RAM vs 33792); vm_compressor=2 (in-RAM compressor)
        node('defaults', [
            ('sleep-disabled', struct.pack('<I', 1)),
            ('kern.maxvnodes', struct.pack('<I', 20480)),
            ('kern.vm_compressor', struct.pack('<I', 2)),
        ]),
        node('options', []),
        *([node('buttons', [('compatible', b'buttons\0'), ('device_type', b'buttons\0'),
                            ('button-names', b'hold\0voldown\0volup\0'),
                            ('home-button-type', struct.pack('<I', 2))])]
          if apple_identity else []),
        node('product', [
            ('product-name', b'iPhone X\0' if args.iphone_identity else (b'iPad Pro (12.9-inch) (2nd generation)\0' if args.ipad_identity else b'Amazon Fire HD 8 (2020)\0')),
            ('model', b'amazon,onyx\0'),
            *([('product-description', b'iPhone X\0'),
               ('artwork-device-idiom', b'phone\0'),
               ('artwork-device-subtype', struct.pack('<I', 1792)),
               ('artwork-scale-factor', struct.pack('<I', 2)),
               ('artwork-display-gamut', b'sRGB\0'),
               ('compatible-device-fallback', b'iPhone9,2\0'),
               ('product-id', bytes.fromhex(args.product_id)),
               ('thin-bezel', struct.pack('<I', 1))] if args.iphone_identity else
              [('product-description', b'iPad Pro (12.9-inch) (2nd generation)\0'),
               ('artwork-device-idiom', b'pad\0'),
               ('artwork-device-subtype', struct.pack('<I', 2732)),
               ('artwork-scale-factor', struct.pack('<I', 2)),
               ('artwork-display-gamut', b'sRGB\0'),
               ('compatible-device-fallback', b'iPad6,7\0'),
               ('product-id', bytes.fromhex('e9fefef6e6f9d12a5ba1a2551866cbbd749f0ec3')),
               ('thin-bezel', struct.pack('<I', 1))] if args.ipad_identity else []),
        ]),
        node('arm-io', [
            ('device_type', b'arm-io\0'),
            ('#address-cells', struct.pack('<I', 2)),
            ('#size-cells', struct.pack('<I', 2)),
            ('ranges', struct.pack('<QQQ', 0, ARMIO_BASE, 0x00100000)),
        ], [
            node('intc', [
                ('compatible', b'arm,gic-v3\0'),
                ('reg', struct.pack('<4Q',
                                    GIC_DIST - ARMIO_BASE, GIC_DIST_SIZE,
                                    GIC_REDIST - ARMIO_BASE, GIC_REDIST_SIZE)),
                ('redistributor-stride', struct.pack('<Q', 0x20000)),
            ]),
            node('disp0', [
                ('device_type', b'display-subsystem\0'),
                ('display-timing-info', bytes.fromhex(
                    '2003000032000000330000003200000000050000da0000000600000032000000')),
                ('display-carveout-inhibitcache', struct.pack('<I', 1)),
                ('display-default-color', struct.pack('<I', 0)),
            ]),
            node('displayport0', [
                ('device_type', b'displayport\0'),
                ('primary_display', struct.pack('<I', 0)),
            ]),
        ]),
        node('mali', [
            ('compatible', b'mediatek,mali\0arm,mali-bifrost\0'),
            ('reg', struct.pack('<4Q', 0, 0x13040000, 0, 0x4000)),
        ]),
    ])

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(tree)
    print(f'onyx ADT: {len(tree)} bytes, dram {args.dram_size:#x}, owned {args.owned_memory_size:#x}, timebase {TIMEBASE}')


if __name__ == '__main__':
    main()
