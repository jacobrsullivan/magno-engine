# magnetoforce/ — the field engine

Layer 3 of the runtime ([../docs/architecture.md](../docs/architecture.md)). This is the
product; the host and rigid-body solver are commodities.

## Build and test

```bash
cd magnetoforce && make test
```

**GDExtension** (0c) — needs `godot-cpp` at `../.godot-cpp` (4.5 branch) and SCons:

```bash
cd magnetoforce && ../.buildenv/bin/scons -j8 target=template_debug
```

Two traps, both hit and both worth knowing (activity_log I-15):
plain `.dylib`, **not** godot-cpp's macOS `.framework` layout — the framework never
registered; and Godot only loads extensions listed in `.godot/extension_list.cfg`, which
only an **editor** import generates (`godot --headless --editor --quit --path game`).

No cmake, no test framework — a hand-written Makefile and a 30-line harness. Phase 0
needs four kinds of test; installing tooling would cost more than it saves.

| Binary | Step | Covers |
|---|---|---|
| `test_analytic` | 0b.1 | Direction, polarity reversal, monotonic falloff, symmetry, suppression, inert early-out, purity |
| `test_soak` | 0b.2 | 200k randomised configs: no NaN, clamp never exceeded, no force discontinuity (**this retires the model half of R-1**) |
| `test_clamp_regression` | 0b.3 / TWIN-4 | Runs against the shipped sheet; asserts the PARAM-4 coupling; verifies the loader **refuses** bad sheets |
| `test_lut` | Phase 3 / TWIN-5..7 | The baked hero-magnet LUT loads, stays small, refuses tampering, truncation, bad magic and a future version |

```bash
./build/fit_params    # solve the derived constants; prints a sheet fragment
```

## Layout

```
include/magnetoforce/magnetoforce.h   Public API — the whole surface
src/magnetoforce.cpp                  Field, materials, hardening, clamps
src/params.cpp                        Parameter sheet loader
params/default.params                 The shipped sheet
tools/fit_params.cpp                  Solves m_sat, chi, falloff_comp; validates capture time
src/lut.cpp                           Baked-LUT loader with checksum refusal (PR-14)
tests/                                Harness + four test binaries
gdextension/magneto_field.{h,cpp}     Godot wrapper: SoA mirror, broadphase, application
gdextension/register_types.cpp        Extension entry point
SConstruct                            GDExtension build
```

## Scope

Two-pole source only (FS-7c — the point-dipole band is deliberately not built).
All five material classes (ferro, permanent magnet, conductive, diamagnetic, inert),
latched-module emitters under a hard cap, and pulse / AC modulation of the core moment.

**Latching is implemented** (pulled forward from Phase 1 to test 0c.3's hypothesis): the
ATT-2 five-state machine lives in the pure core with state passed in and out via
`LatchIO`, and the wrapper executes it. MagnetoForce decides, the host executes.

`attach_mode` selects execution: **`Compound`** (default — absorb the shape into the core
body) or `Constraint` (6DOF fixed joint). Compound is ~3× faster at 40 bodies and far less
spiky; constraints are retained for the growing edge and breakable attachments (ATT-Q1).

**Absorbed bodies are re-injected into the evaluation mirror each tick** (ATT-5a). They
leave the broadphase when their shapes are cleared, and without re-injection they can
never break — a PR-7 failure that passes every performance metric.

## Invariants this code must keep

1. `MagnetoStep()` is **pure** — same inputs, identical outputs. Tested. It is what
   makes the engine testable headlessly and the injection path swappable
   ([../docs/architecture.md](../docs/architecture.md) §4).
2. No Godot types, no nodes, no scene graph. There are none in this directory.
3. Never evaluate at $r = 0$; force and torque clamp below contact-solver authority.
4. Field and constraint never both pull the same body.
5. Shape force **magnitude**, never $\mathbf{B}$ — see
   [../docs/subsystems/parameters.md](../docs/subsystems/parameters.md) PARAM-6a.

## Measured (desktop, 0c)

| | |
|---|---|
| Applied force vs `MagnetoStep()` | 5120 checks, **0 mismatches**, worst delta 0.0 N |
| Server-direct vs node callbacks | server-direct **1.50x faster** — D-1 confirmed |
| Total MagnetoForce cost | **28 us p95** against a 1000 us budget |
| Latching effect on clamp activation (N=48) | **100% → 2.6%** |
| Compound vs constraint attachment (40 bodies) | physics p95 **1.64 ms vs 4.00–6.84 ms**; variance 0.01 ms vs 2.8 ms |
| Settled penetration with latching | **zero at every density up to 48 bodies** |

## Known gaps

- `F_max` (72 N) is a **gameplay** limit, not a solver-authority limit: Jolt was measured
  holding 10 MN, so the clamp sits five orders of magnitude below what the solver can
  absorb (FS-4a, PARAM-3). CCD on every body is what prevents tunnelling (FS-4b).
- `tau_max` is validated by the permanent-magnet half of the soak (MAT-6a).
- **Transient overlap on arrival is accepted at a 50%-of-half-extent tripwire** (PR-5 5c);
  settled penetration must be zero and is, on desktop and on device.
- **ATT-6 is mandatory, not polish.** Without pose-recentre-on-latch, constraints freeze
  arrival overlap permanently — worse than not latching (I-19).
- FS-12 binds this directory too: never instantiate `Ref` objects per tick (FS-12b).
- `R_near` is loaded from the sheet and documented, but the solver does not read it: the
  point-dipole band it bounds was never built (FS-7c). Treat it as reserved.
