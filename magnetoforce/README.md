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
tests/                                Harness + three test binaries
gdextension/magneto_field.{h,cpp}     Godot wrapper: SoA mirror, broadphase, application
gdextension/register_types.cpp        Extension entry point
SConstruct                            GDExtension build
```

## Scope

Two-pole source only (FS-7c — the point-dipole band is deliberately not built).
Ferromagnetic and inert materials only.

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

- `F_max` is the **derived** 72 N, not a measured ceiling. FS-4a requires replacing it
  with 0a.2's measurement, then re-running `fit_params` and the soak
  ([../activity_log.md](../activity_log.md) I-2).
- `tau_max` is unvalidated — ferro produces zero torque by construction, so nothing
  here exercises it (I-7).
- ~~FS-5 suppression triggers on radius alone~~ — contact predicate added in 0c.1.
- **0c.3 conditionally passes**: settled penetration is zero, but arrival-transient
  overlap during a ~6 m/s impact still exceeds slop, and that verdict rests on a pass
  criterion changed mid-experiment. Owner decision pending (I-20, ATT-Q5).
- **ATT-6 is mandatory, not polish.** Without pose-recentre-on-latch, constraints freeze
  arrival overlap permanently — worse than not latching (I-19).
- FS-12 binds this directory too: never instantiate `Ref` objects per tick (FS-12b).
