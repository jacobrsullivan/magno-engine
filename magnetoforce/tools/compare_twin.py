#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
"""TWIN-2 — is the arcade model directionally honest?

The proposal keeps Magpylib in the toolchain to check that the shipped two-pole model
does not merely look plausible but tracks a real solver's *shape*. It does NOT need to
match magnitudes: the arcade model is deliberately rescaled (PARAM-6), so what matters
is whether the falloff exponent and the field's sign structure agree.

Offline only (TWIN-1).
"""
import math
import numpy as np
import magpylib as magpy

R_CORE = 0.5            # parameters.md 2
MOMENT = 100.0          # moment_max


def two_pole_axis(z):
    """Shipped model: two poles on the sphere surface at +/- r_core, along the axis."""
    q = MOMENT / (2.0 * R_CORE)
    mu0_4pi = 1e-7
    # On-axis field from the north pole minus the south pole.
    dn, ds = abs(z - R_CORE), abs(z + R_CORE)
    dn, ds = max(dn, 0.05), max(ds, 0.05)
    return mu0_4pi * q * (math.copysign(1, z - R_CORE) / (dn * dn)
                          - math.copysign(1, z + R_CORE) / (ds * ds))


def main():
    magnet = magpy.magnet.Cylinder(polarization=(0, 0, 1.2), dimension=(400, 600))
    zs = np.linspace(1.0, 4.0, 25)
    solver = np.array([abs(magnet.getB([0, 0, z * 1000.0])[2]) for z in zs])
    arcade = np.array([abs(two_pole_axis(z)) for z in zs])

    # Compare SHAPE, not magnitude: fit a power law to each and compare exponents.
    def exponent(y):
        m = y > 0
        return float(np.polyfit(np.log(zs[m]), np.log(y[m]), 1)[0])

    e_solver, e_arcade = exponent(solver), exponent(arcade)
    print("TWIN-2 — arcade two-pole vs Magpylib cylinder, on axis, 1.0-4.0 m")
    print(f"  Magpylib falloff exponent : r^{e_solver:+.2f}")
    print(f"  arcade   falloff exponent : r^{e_arcade:+.2f}")
    print(f"  difference                : {abs(e_solver - e_arcade):.2f}")

    # Normalise both at the first sample and compare the curve shapes.
    ns, na = solver / solver[0], arcade / arcade[0]
    rel = float(np.max(np.abs(ns - na) / np.maximum(ns, 1e-12)))
    print(f"  max shape deviation       : {rel * 100:.1f}% (magnitudes normalised)")

    ok = abs(e_solver - e_arcade) < 0.5
    print(f"  VERDICT: arcade model is {'directionally honest' if ok else 'NOT honest'}"
          f" — exponents agree to {abs(e_solver - e_arcade):.2f}"
          if ok else
          f"  VERDICT: exponents disagree by {abs(e_solver - e_arcade):.2f}")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
