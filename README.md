# magno-engine

> **Live Playable Demo (WebAssembly + WebGL2):** [https://magnetocore.vercel.app](https://magnetocore.vercel.app)  
> **Engine Architecture & Benchmarks (GitHub Pages):** [https://jacobrsullivan.github.io/magno-engine/](https://jacobrsullivan.github.io/magno-engine/)  
> **MagnetoCore Game Showcase (`magnetocore-game`):** [https://jacobrsullivan.github.io/magnetocore-game/](https://jacobrsullivan.github.io/magnetocore-game/)

Physics runtime for **MagnetoCore** — a mobile game whose avatar is a spherical core
with a player-driven electromagnetic field and latchable modules.

The product is **MagnetoForce**: a small C++ layer that evaluates an arcade-stable
magnetic field model and injects force/torque into a commodity rigid-body solver each
physics tick. The host engine and the rigid-body solver are *not* being written here.

## Three-layer runtime

| Layer | Choice | Role |
|---|---|---|
| 1. Host | Godot 4.x | Mobile export (iOS/Android), scene graph, input, render |
| 2. Rigid bodies | Jolt Physics (Godot's backend) | Contacts, friction, CCD, constraints, broadphase |
| 3. Field | **MagnetoForce** (C++ GDExtension) | Dipole/two-pole field, material classes, latch/break, emitter budget |

Dedicated field solvers (Magpylib et al.) stay **offline** — for fitting constants,
baking LUTs, and regression-testing clamps. They never ship in the mobile binary.

## Layout

```
activity_log.md Maintainer's engineering log — local only, not published (see below)
docs/           Governing documents — start at docs/README.md
notes/          roadmap.md — active focus and trajectory
game/           Godot 4.x project (host). scenes/ scripts/ addons/
magnetoforce/   C++ GDExtension source — the actual engine work
magnetoforce/tools/   Offline authoring tools. Never shipped: constant fitting,
                      emitter benchmarking, Magpylib twin and LUT bake
```

## Governing documents

| Document | Answers |
|---|---|
| [docs/requirements.md](docs/requirements.md) | What must be true to ship — PR-1..PR-14, assumptions, non-requirements |
| [docs/architecture.md](docs/architecture.md) | Three layers, tick order, data model, API, invariants |
| [docs/subsystems/](docs/subsystems/) | Field solver, materials, attachment, authoring/debug, offline twin |
| [docs/performance.md](docs/performance.md) | Budget, measurement protocol, the Phase 0 gate |
| [docs/implementation-plan.md](docs/implementation-plan.md) | Risk-ordered build sequence and pre-agreed failure responses |
| [docs/risks.md](docs/risks.md) | How this fails, and what is being done about it |
| [docs/magnetocore-proposal.md](docs/magnetocore-proposal.md) | Source of record — the original rationale |

Index and requirement-ID scheme: [docs/README.md](docs/README.md).

## Physics model in one screen

- **Core** = controllable dipole `m` at the sphere centre. Player sets strength,
  polarity, and axis. Far field falls off as `1/r^3`; the last few centimetres switch
  to a finite two-pole pair.
- **Material classes** (every dynamic body has exactly one): ferromagnetic,
  permanent-magnet, conductive, diamagnetic, inert. The class decides force, torque,
  and whether it can latch.
- **The contact singularity is the main numerical risk.** Point dipoles diverge at
  `r → 0`. Forces are evaluated at a floored radius, clamped below contact-solver
  authority, and suppressed entirely once the latch system takes the body.
- **Attachment** is a five-state machine — Free → Captured → Contacting → Latched →
  Released — with a magnetic predicate instead of Katamari's "smaller than me".
  Latching rebuilds mass and inertia; a core carrying a steel plate should feel
  heavier and off-axis.

## Performance envelope (the gate, not an aspiration)

| Budget | Target |
|---|---|
| Frame | 60 FPS / 16.7 ms |
| MagnetoForce | ≤ 1 ms |
| Rigid-body solver | ≤ 5 ms |
| Dynamic bodies | ≥ 64 active, 200 present |
| Field emitters | 8 hard cap in v1 |
| Device | iPhone SE (3rd gen) + a Snapdragon 7-series Android, both pinned |

## Phases

- **Phase 0 — vertical slice (~3–4 weeks).** Godot project on a pinned device, sphere
  core, player strength/polarity, ferro cubes with softened near field, frame-time HUD.
  Built risk-first in four steps — see
  [docs/implementation-plan.md](docs/implementation-plan.md).
  *Exit: (1) 40 cubes slam the core at 60 FPS without explosions, and (2) a
  hand-authored 32-body static compound plus 40 free cubes holds 60 FPS.*
- **Phase 1 — latch and materials.** Latch/break state machine, compound attachment,
  mass/inertia update, permanent-magnet and inert classes, debug overlay.
- **Phase 2 — modules as the toy.** Latched objects as emitters/modifiers, conductive
  eddy drag, emitter budget, designer parameter sheet.
- **Phase 3 — verbs and fidelity.** Pulse/AC modes, one Magpylib LUT bake, device lab.

**Phase 0 is a gate.** If either criterion fails, the answer is to reduce body count,
radius, or solver islands — not to add fidelity.

## Status

**All four phases (0–3) implemented, passing on desktop and on an iPhone 15 (A16)
release build (2026-10-31).** Every requirement that can be verified headlessly is
verified. What remains needs hardware or a human: a floor-class device for PERF-7, a
playtest of clump handling (R-2), and the debug overlay's rendered surface (R-4).

```bash
cd magnetoforce && make test                                 # headless core, 4 suites
godot --headless --path game scenes/demo_playground.tscn     # interactive playground / self-test
godot --headless --path game scenes/gate_0d.tscn             # Phase 0 exit criterion 1
godot --headless --path game scenes/phase1_playable.tscn     # Phase 1 exit criterion
godot --headless --path game scenes/phase2_modules.tscn      # Phase 2 exit criterion
godot --headless --path game scenes/phase3_verbs.tscn        # Phase 3 pulse / AC verbs
```

| | |
|---|---|
| Headless field core (0b) | 110 + 800,327 + 23 + 22 checks green |
| GDExtension integration (0c.1/0c.2) | `MagnetoField` + `MagnetoBody`; applied force matches `MagnetoStep()` exactly; server-direct 1.50× faster |
| Latching | implemented; clamp activation 100% → 2.6%; **zero settled penetration** |
| Attachment | compound shapes (visible meshes preserved, per-shape break impulse); physics p95 12.55 → **3.30 ms** |
| **Exit criterion 1** | **PASS (desktop)** — p95 3.30 ms vs 5 ms; PR-5 5a–5e all pass |
| **Exit criterion 2** | **PASS (desktop)** — p95 3.02 ms vs 5 ms |
| **Phase 1 exit criterion** | **PASS (desktop)** — build a clump, 20→60 kg, reverse polarity (repels magnets, holds ferro), throw it |
| **Phase 2 exit criterion** | **PASS (desktop)** — three modules that genuinely play differently |
| **v0.2 Pairwise & Environmental Emitters** | **PASS (desktop)** — budgeted body-to-body magnet/ferro interactions (`pairwise_enabled`, `pairwise_max = 16`) + standalone `StaticBody3D`/`AnimatableBody3D` world emitters |
| **v0.3 Gameplay Enablers (`E-1..E-5`)** | **PASS (desktop)** — Godot lifecycle signals (`body_latched`, `body_broken`, `emitter_budget_culled`), per-body `can_latch` & `break_force_scale`, `sample_field_at()` with pairwise support, CoM trim assist (`com_trim_assist`), and shape anisotropy for elongated `Ferro` beams |
| Materials | all five classes implemented; untagged bodies default to `Inert`; `MagnetoBody` child node infers shape geometry |
| Emitter budget | hard cap verified (12 supplied ≡ 8); R-3 measured at 1.36×, not 9× |
| **Phase 3** | **PASS (desktop)** — pulse peaks at exactly 3.00×; AC drives a free magnet 16× in 2 s |
| LUT bake | genuine Magpylib bake (`hero_cylinder.lut`, 64 KB), wired into `FieldAt()` & `MagnetoField.lut_path`; refusal path verified |
| Debug overlay & Playground | built-in 3D `ImmediateMesh` overlay (`debug_draw_enabled`) + interactive `scenes/demo_playground.tscn` |
| Twin check | arcade model directionally honest — $r^{-3.31}$ vs Magpylib $r^{-3.06}$ |
| Permanent magnets | implemented; $\tau_{\max}$ validated at last (188,660 samples) |
| Clump scaling (ATT-Q3) | sub-linear — p95 1.26 / 1.32 / 2.12 / 4.25 ms at 8 / 16 / 32 / 64 bodies |
| **Device gate (PERF-7)** | **Measured, not satisfied** — iPhone 15 (A16) release build: 64 bodies at **2.92 ms of 6 ms**, 20-min soak flat. The A16 is above the pinned floor, so the gate still needs a floor-class device |
| **Playtest (R-2)** | **NOT done** — ATT-4 now shifts mass and inertia, which is exactly what R-2 warns about |

The gate's frame-time failure was solver-side — 40 fixed joints forming one constraint
island. **ATT-Q1 was settled on measured cost and compound shapes implemented**, taking
physics p95 from 12.55 ms to 3.30 ms. MagnetoForce itself never exceeded ~29 µs against
its 1000 µs budget.

**The desktop pass was read with care, and the device run confirmed it.** The 3–8×
desktop-to-phone slowdown the gate was planned around measured 1.15–1.45× on an A16, and
the whole suite holds roughly 2× headroom there in a release build after a 20-minute soak
([docs/performance.md](docs/performance.md) §2b). The A16 is above the pinned floor, so
the gate still wants a slower handset.

Six rules were falsified by measurement during Phase 0 — all adopted on clean reasoning
and killed by data. Each is recorded where it bit, in the governing document it changed;
that record is the best argument for the headless-first, gate-early sequencing.

### Two findings worth knowing before you read the specs

- **Physical falloff doesn't play.** Gradient force goes as $r^{-4}$, which makes the
  outer ~80% of the field imperceptible — capture from the field edge takes ~12 s. The
  engine uses a designer-tunable exponent (default 2.0) in the far and mid bands and
  keeps physical falloff only near contact.
- **The two-pole model is the primary path**, not a near-contact special case. At this
  scale the point dipole is only honest in a thin outer shell.

## Building

A fresh clone cannot build until you bootstrap: `godot-cpp` and the SCons environment are
fetched, not committed. Exact commands, pinned refs, the house rules and the measurement
protocol are in **[CONTRIBUTING.md](CONTRIBUTING.md)**.

Fastest useful loop, needing neither Godot nor a device — four suites, ~800,000 checks:

```bash
cd magnetoforce && make test
```

To build `template_debug` + `template_release` binaries and package a self-contained
`addons/magnetoforce/` zip archive locally:

```bash
./scripts/package-addon.sh v0.3.0
```

## A note on `I-` citations

The documents and code comments cite numbered findings — `activity_log I-65`, `I-73`,
and so on. These refer to **`activity_log.md`, a running engineering log that is kept
local and is not published**. The citations are deliberately left in place as provenance
markers: they record that a particular line exists because something was measured rather
than assumed, and wherever that reasoning is load-bearing it is summarised in the
document itself. You do not need the log to build, test, or understand the engine.

## License

Licensed under the **Apache License, Version 2.0** — see [LICENSE](LICENSE) and
[NOTICE](NOTICE).

Apache-2.0 was chosen over a permissive-but-patent-silent licence (MIT/BSD) because this
is an engine component intended to be linked into other people's products: the express
patent grant in §3 is the part that matters to anyone shipping a game on top of it.

**On dependencies:** no third-party source is vendored here. godot-cpp, Godot and Jolt
are fetched at build time and are MIT-licensed — and because MagnetoForce links
**statically** on iOS, that MIT code ends up inside any shipped binary and its
attribution travels with it. `NOTICE` records this; read it before you distribute.
