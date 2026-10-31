#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
"""TWIN-3 — bake a hero magnet's near field into a lookup table.

Uses Magpylib, which is an OFFLINE tool only (TWIN-1): nothing here ships, and the
runtime never imports Python. The output is a small binary the C++ core mmaps.

The hero piece is a CYLINDER magnet — genuinely non-spherical, and axisymmetric, so the
LUT is 2D in (r, z) rather than 3D in (x, y, z). That is the difference between ~64 KB
and ~8 MB, which is what makes it shippable (TWIN-7).

Format (little-endian):
    magic   'MFLUT\0\0\0'   8 bytes
    version u32
    n_r     u32     samples along r
    n_z     u32     samples along z
    r_max   f32     metres
    z_max   f32     metres (grid spans -z_max .. +z_max)
    checksum u32    FNV-1a over the payload only (TWIN-5)
    payload  f32[n_r * n_z * 2]   (Br, Bz) in tesla, r-major
"""
import struct
import sys

import numpy as np

MAGIC = b"MFLUT\0\0\0"
VERSION = 1


def fnv1a(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def bake(path: str, n_r: int = 64, n_z: int = 128,
         r_max: float = 1.5, z_max: float = 1.5) -> None:
    import magpylib as magpy

    # Hero piece: a cylinder magnet, 0.4 m diameter x 0.6 m tall, polarised along +z.
    # Dimensions in millimetres for Magpylib; polarisation in tesla.
    magnet = magpy.magnet.Cylinder(
        polarization=(0, 0, 1.2),
        dimension=(400, 600),          # diameter, height (mm)
    )

    rs = np.linspace(0.0, r_max, n_r)
    zs = np.linspace(-z_max, z_max, n_z)
    payload = bytearray()
    singular = 0

    for r in rs:
        # Sample on the x-z half-plane; axisymmetry gives every other azimuth.
        pts = np.column_stack([
            np.full_like(zs, r) * 1000.0,   # m -> mm
            np.zeros_like(zs),
            zs * 1000.0,
        ])
        B = magnet.getB(pts)                # tesla, shape (n_z, 3)
        for i in range(len(zs)):
            br, bz = float(B[i][0]), float(B[i][2])
            if not (np.isfinite(br) and np.isfinite(bz)):
                br, bz = 0.0, 0.0
                singular += 1
            payload += struct.pack("<ff", br, bz)

    checksum = fnv1a(bytes(payload))
    header = MAGIC + struct.pack("<IIIffI", VERSION, n_r, n_z,
                                 float(r_max), float(z_max), checksum)
    with open(path, "wb") as f:
        f.write(header)
        f.write(payload)

    size_kb = (len(header) + len(payload)) / 1024.0
    print(f"baked {path}")
    print(f"  grid      {n_r} x {n_z}  (r 0..{r_max} m, z +/-{z_max} m)")
    print(f"  checksum  0x{checksum:08x}")
    print(f"  size      {size_kb:.1f} KB   (TWIN-7: must be shippable)")
    if singular:
        print(f"  WARNING: {singular} non-finite samples zeroed (inside the magnet)")


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "params/hero_cylinder.lut"
    bake(out)
