# MagnetoCore — Requirements

**Status:** baseline, distilled from [magnetocore-proposal.md](magnetocore-proposal.md).
**Governs:** what must be true for the product to ship. Not how it is built — see
[architecture.md](architecture.md).

Requirement IDs `PR-1..PR-14` are carried forward unchanged from the proposal so
external references keep working. Subsystem requirements (`FS-*`, `MAT-*`, `ATT-*`,
`PERF-*`, `TWIN-*`) live in the subsystem specs and each trace back to a PR here.

## 1. Product definition

**MagnetoCore** is a mobile game whose avatar is a spherical core with a player-driven
electromagnetic field. Loose objects slam in, lock on, and then change how the field
behaves — iron concentrates it, copper damps motion, a second magnet fights the core,
a coil pulses.

The engineering product inside it is **MagnetoForce**: a field layer that injects force
and torque into a commodity rigid-body solver each physics tick.

## 2. Assumptions

Stated so they can be reversed without rewriting the engine. If one of these flips,
re-read this document before writing code.

| ID | Assumption |
|---|---|
| A-1 | 3D rigid-body world; camera may be 3D or 2.5D |
| A-2 | iOS and Android are the launch platforms |
| A-3 | Dynamic bodies are rigid and material-categorized; five fixed shapes/sizes to begin. 0.3 m is a *measured good* reference size, **not** a derived floor — PARAM-11 was falsified (I-23) |
| A-8 | **Core radius is fixed at 0.5 m and field reach is absolute, not proportional** (PARAM-12, PARAM-13). Scaling the core is not a free visual lever — it kills ATT-4, because looks scale as $r$ and mass as $r^{3}$ |
| A-4 | Electromagnetism is arcade-plausible, not Maxwell-accurate |
| A-5 | Single-player first; determinism serves debug/replay, not lockstep netcode |
| A-6 | 60 FPS on a mid-range SoC is the design point; 30 FPS is the floor, not the target |
| A-7 | One player-controlled field source at the core, plus a hard-capped set of module emitters |

## 3. Priority definitions

| Priority | Meaning |
|---|---|
| **P0** | Ships in the vertical slice (Phase 0). Blocking. |
| **P1** | Required for the first playable (Phase 1–2). Blocking for that milestone. |
| **P2** | Differentiation. Not blocking. |

## 4. Requirement register

Each requirement carries an acceptance test. A requirement with no way to fail its test
is not a requirement, it is a wish.

### Core body and control

**PR-1 — Avatar body.** *(P0)*
The avatar is a spherical rigid body with a sphere collider, tunable mass and inertia,
and continuous collision detection against the world. **CCD is likewise required on
every dynamic body that can enter the field**, not only the core (PARAM-3a, FS-4b).
*Accept:* core driven at maximum designed speed into a thin static wall never tunnels
through, across 1000 trials.
*Measured 2026-08-23 (0a.2, desktop):* with CCD, no tunnelling of a 2 cm collider up to
10 MN. Without CCD, tunnelling at 100 N.

**PR-2 — Player field control.** *(P0)*
The player continuously sets field **strength**, **polarity**, and **axis**, with an
on/off or release control.
*Accept:* all four inputs are readable per tick and take effect on the same tick they
change; polarity reversal produces a visible response within 2 frames.

### Materials and force

**PR-3 — Material classes.** *(P0)*
Every dynamic object carries exactly one material class: ferromagnetic,
permanent-magnet, conductive, diamagnetic, or inert. The class determines force,
torque, and latch eligibility.
*Accept:* a scene with one body of each class shows five distinct, documented
behaviours under identical field input. See [subsystems/materials.md](subsystems/materials.md).

**PR-4 — Force and torque injection.** *(P0)*
The field applies force and torque every physics tick to bodies inside a designer
radius. Attract, repel, and align are independently tunable.
*Accept:* zeroing the align gain removes torque without changing linear force; zeroing
the attract gain removes linear force without changing torque.

**PR-5 — Softened near field.** *(P0)*
Near-field forces are softened and bounded so that sustained field load cannot drive a
body into another body or through it. No tunnelling, no explosions, no NaNs when two
magnetic bodies touch.

*Accept*, from a 10-minute soak at maximum field strength with bodies in permanent
contact, post-thermal-soak on a pinned device:

| # | Criterion | Bound |
|---|---|---|
| 5a | Non-finite values (NaN/inf) in any pose or velocity | **zero** |
| 5b | **Settled** interpenetration — any overlap persisting past the arrival transient | **zero** |
| 5c | Transient overlap during arrival | **≤ 50% of the body's half-extent** — a regression tripwire, not a derivation. See below |
| 5d | Velocity spikes above the designed clamp | **zero** |
| 5e | Clamp activation in normal play | a few percent (PARAM-5); permanent activation means the pile-up is outrunning latching |

**Why 5b and 5c replace "zero interpenetration beyond solver slop".** That original
wording is not satisfiable by any rigid-body engine: a body arriving at capture speed
covers ~10 cm in a 16.7 ms step, so it *will* end a step already overlapping, and the
solver needs a tick or two to push it out. A requirement no implementation can meet is
not a safety net — it is one that quietly gets waived. Splitting it into *settled*
(must be zero) and *transient* (bounded, and bounded by a rule that scales with impact
speed and tick rate) is both satisfiable and strictly more testable.

**5b is the one that guards R-1.** Runaway instability shows up as overlap that does not
resolve. Transient overlap on impact is the solver absorbing an impact.

**5c is accepted on evidence, and its bound is a tripwire.** The original threshold came
from PARAM-11, which was falsified — it predicts larger bodies give more margin, and the
measured opposite holds once pile packing dominates
([subsystems/parameters.md](subsystems/parameters.md) §6). No pile-aware derivation
exists, so 5c is set from measurement instead:

- Measured **41–42%**, stable across body sizes (0.3 m and 0.45 m), across both attach
  modes (constraint 42%, compound 41%), and across repeated runs.
- Settled penetration was **zero in every one of those configurations**.
- The physical failure point is roughly **100%** of half-extent, where the body's centre
  passes the contact surface and the solver can resolve in the wrong direction. The 50%
  bound leaves ~2× margin to that, and ~1.2× over what is measured today.

**Its job is to catch drift, not to prove safety.** A retune that raises impact speed, a
new material class that closes faster, or a smaller shape will move this number, and 5c
is what notices. Treat a breach as a signal to re-measure the pile behaviour, not as
licence to raise the bound again.

This remains the hardest P0 to pass — see [risks.md](risks.md) R-1.

**PR-10 — Conductive and permanent-magnet response.** *(P1)*
*DONE — permanent magnets 2026-08-23 (MAT-6), conductive 2026-08-28 (MAT-5).*
Conductive bodies get velocity-dependent drag in the field (eddy stand-in). Permanent
magnets get torque toward alignment plus dipole–dipole force.
*Accept:* a copper ring dropped through the field measurably decelerates; a bar magnet
released off-axis rotates to alignment and settles without oscillating forever.

### Attachment

**PR-6 — Latch.** *(P0)*
On sustained contact plus attraction above a threshold, an object latches to the core
as a constraint or compound body. Latch updates mass, inertia, and collision shape.
*Accept:* after latching a heavy plate, the core's total mass and inertia tensor
change by the expected amount, and the change is observable in handling.

**PR-7 — Detach.** *(P0)*
Field drop, polarity reversal, or an impulse above break force detaches a latched
object. Detach is predictable, not random.
*Accept:* given identical initial conditions, the break impulse threshold reproduces
within tolerance across 100 trials. Same input, same outcome.

**PR-9 — Modules as emitters.** *(P1)* *DONE 2026-08-28.*
Latched modules can become extra field sources or modifiers (concentrate, extend,
pulse, damp). Active emitters are budgeted; excess modules become cosmetic.
*Accept:* latching a 9th emitter-capable module with a cap of 8 leaves the module
physically attached and visually present but contributing zero field.

### Authoring and tooling

**PR-11 — Designer-facing parameters.** *(P1)*
Designers author strength, falloff, latch, break, saturation, and radius as game
numbers. SI units are an optional debug view, not the authoring default. Starting
values and derivation rules: [subsystems/parameters.md](subsystems/parameters.md).

Note that **falloff is explicitly non-physical** — a tunable exponent $p$ (default 2.0)
rather than the physical $r^{-4}$. This is within PR-11's original intent but is a
conscious departure worth naming; see parameters.md §5 and R-4.
*Accept:* a designer can retune core feel end-to-end without touching C++ or reading
a single tesla value.

**PR-12 — Debug overlay.** *(P1)*
The overlay draws field axis, radius, per-body force and torque, latch state, and
emitter budget.
*Accept:* all five are visible simultaneously on device, and the overlay itself costs
under 1 ms.

**PR-13 — Pulse and AC modes.** *(P2)* *DONE 2026-08-28.*
Optional pulse and low-frequency AC modulation for "throw" and "spin-up" verbs,
without a full Maxwell solve.
*Accept:* a pulse produces a repeatable impulse; AC produces sustained oscillation
without instability.

**PR-14 — Offline LUT bake.** *(P2)* *DONE 2026-08-28 — a genuine Magpylib bake, 64 KB,
with the refusal path verified.*
An offline Magpylib bake can replace the analytic near field of a hero object with a
small lookup table, with a checksum keeping runtime and bake in sync.
*Accept:* a runtime whose LUT checksum mismatches the baked asset refuses to load it
and says so loudly. See [subsystems/offline-twin.md](subsystems/offline-twin.md).

### Performance

**PR-8 — Frame budget.** *(P0)*
The simulation holds 60 FPS on the pinned target devices with at least 64 dynamic
bodies and 8 active field emitters. Physics + MagnetoForce stay inside 6 ms of a
16.7 ms frame, split 1 ms MagnetoForce / 5 ms solver.
*Accept:* see [performance.md](performance.md) for the measurement protocol. Measured
on device, in a release build, at sustained thermal load — not in the editor.

## 5. Non-requirements

Explicitly out of scope for v1. These are not "later", they are "not unless the
project changes shape".

- **Fine particulate** — iron filings, dust, sand. **Status: closed 2026-08-28 on
  measurement.** 0.20 m and 0.12 m bodies blow the frame budget (6.18 / 5.83 ms against
  5 ms), and 0.12 m breaches the overlap tripwire at 67%. Density comes from *count*, not
  size — 64 bodies at 0.30 m run comfortably. Earlier note, now superseded: reopened 2026-08-23. It
  was declared out of scope because of the PARAM-11 body-size floor; that rule has since
  been falsified (smaller bodies measured *better*). Particulate is now limited by
  **solver cost**, not by penetration — and that limit has not been measured. Decide it
  against the ATT-Q1 compound work, not against overlap. See
  [subsystems/parameters.md](subsystems/parameters.md) §6.
- Solving Maxwell's equations, eddy-current FEM, or hysteresis loops on device.
- Soft-body deformation of attached metal.
- Fluid, granular, or MPM coupling.
- Multiplayer lockstep.
- Shipping Python, Magpylib, Chrono, MuJoCo, or Genesis in the mobile binary.

## 6. Traceability

| PR | Subsystem spec | Phase |
|---|---|---|
| PR-1, PR-2 | [architecture.md](architecture.md) (host/solver layers) | 0 |
| PR-3, PR-10 | [subsystems/materials.md](subsystems/materials.md) | 0 / 1 |
| PR-4, PR-5, PR-13 | [subsystems/field-solver.md](subsystems/field-solver.md) | 0 / 3 |
| PR-6, PR-7 | [subsystems/attachment.md](subsystems/attachment.md) | 1 |
| PR-9 | [subsystems/field-solver.md](subsystems/field-solver.md) §5 | 2 |
| PR-11 | [subsystems/parameters.md](subsystems/parameters.md), [subsystems/authoring-and-debug.md](subsystems/authoring-and-debug.md) | 0 / 1 |
| PR-12 | [subsystems/authoring-and-debug.md](subsystems/authoring-and-debug.md) | 1 / 2 |
| PR-14 | [subsystems/offline-twin.md](subsystems/offline-twin.md) | 3 |
| PR-8 | [performance.md](performance.md) | 0 (gate) |

## 7. Open questions

Carried into [../notes/roadmap.md](../notes/roadmap.md); listed here because they are
requirement-level, not implementation detail.

- ~~**Q-1.** Which exact devices constitute the PR-8 target?~~ **Closed** by
  [performance.md](performance.md) §2a (D-3). iOS pinned to iPhone SE 3rd gen; the
  Android unit is a purchase action against a recorded spec floor.
- **Q-2.** Compound shape vs. fixed constraints for latching — PR-6 permits either.
  Decide in Phase 1 on measured cost, not preference. **Deliberately left open.**
- ~~**Q-3.** No requirement constrains the *clump*.~~ **Closed** by D-4a — Phase 0 exit
  criterion 2 requires a 32-body static compound to hold frame. Clump *size bound*
  remains open as ATT-Q3.
- **Q-4.** The proposal states an emitter cap of 8 in the performance envelope and
  "8 (P0) / 16 (P1)" in the engine section. This register takes **8 as the v1 hard cap**
  (PR-8, PR-9); 16 is deferred and unbudgeted.
