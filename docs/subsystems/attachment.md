# Subsystem — Attachment

**Parent:** [../architecture.md](../architecture.md) Layer 3.
**Satisfies:** PR-6, PR-7.
**Owns:** the latch/break state machine, mass and inertia rebuild, constraint lifecycle.

## 1. Principle

Katamari is the mechanical analogue: a sticky sphere grows by taking objects with it.
MagnetoCore is the same state machine with a **magnetic predicate** instead of
"smaller than me".

## 2. State machine

| State | Meaning | Forces acting |
|---|---|---|
| **Free** | Outside the field, or inside but unheld | MagnetoForce only |
| **Captured** | Inside the field radius, still a free body | MagnetoForce only |
| **Contacting** | Colliding with the core or the assembly | MagnetoForce + contacts |
| **Latched** | Fixed or 6DOF constraint, or absorbed into a compound shape | Constraint only — **field attraction suppressed** |
| **Released** | Constraint broken | MagnetoForce resumes |

```
Free ──enter radius──> Captured ──contact──> Contacting
                                                 │
                                    sustained contact
                                  + attraction ≥ threshold
                                                 ▼
  Free <──field resumes── Released <──break──  Latched
```

**ATT-1** *(P0)* — Transitions are evaluated **after** the contact solve, in tick step 5.

**ATT-0** *(P0)* — **Latching is load-bearing for R-1, not only a gameplay feature.**
Measured in 0c.3: with no latch system, stacked bodies each pulling at the clamped
$F_{\max}$ transmit accumulated load to the innermost layer and breach contact slop.
Latching is what removes a contacting body from the field's independent-force set.
Treat a latch regression as a stability bug, not a feature bug.

**ATT-2** *(P0)* — In the Latched state, field force on that body stops entirely.
**The predicate is the state, not the radius.** Suppressing on `r <= R_latch` alone
starves contacting bodies of the attraction they need to reach the latch threshold, and
leaves a force cliff with nothing on the far side to absorb them. The field stops when a
constraint actually owns the body ([../../activity_log.md](../../activity_log.md) I-9,
I-18). The field and the constraint must never both pull the same body — this is
also [field-solver.md](field-solver.md) FS-5, and it is the mechanism that defuses the
contact singularity.

## 3. Latch

**ATT-3** *(P0)* — Latch predicate: sustained contact **and** attraction above a
designer threshold. Both conditions, not either.

**ATT-4** *(P0)* — Latching rebuilds **mass, inertia, and collision shape**. A core
that picks up a steel plate must feel heavier and off-axis. *That is gameplay, not a
bug.*

**ATT-4a** *(P0)* — **This requirement is what fixes the core's scale.** The mass a
latched body contributes goes as its own mass over the core's, and the core's mass grows
as $r^{3}$. Measured: a 2 kg body changes the assembly by **10% at a 0.5 m core, 0.16%
at 2 m, 0.00% at 10 m**. ATT-4 dies between a 1 m and 2 m core. Core radius is therefore
fixed at 0.5 m (PARAM-12) — treat any proposal to enlarge it as a proposal to delete this
requirement. See [parameters.md](parameters.md) §6.

**ATT-5** *(P0)* — Attachment uses Jolt primitives. **Compound absorption is the
default** (`body_add_shape` onto the core, source body removed from simulation);
6DOF fixed constraints are the alternative mode. See ATT-Q1 for the measured basis.

**ATT-5a** *(P0)* — An absorbed body **must remain visible to the state machine**. It
leaves the broadphase when its shapes are cleared, so it has to be re-injected into the
evaluation mirror each tick — otherwise break predicates never run on it and the clump
becomes one-way, failing PR-7 and ATT-7. This is not obvious and it passes every
performance metric while being wrong ([../../activity_log.md](../../activity_log.md)
I-27).

**ATT-5b** *(P0)* — Hold a reference to each absorbed `Shape3D`. The shape RID handed to
the core must outlive the source node.

**ATT-6b** *(P0)* — An absorbed body's collision lives on the core, but its **node is
frozen where it was**. Carry it each tick — world transform = core transform × the local
transform recorded at absorption — or the debris stays behind when the core moves. On
release, hand it the assembly's motion,
$\mathbf{v} = \mathbf{v}_{core} + \boldsymbol{\omega}\times\mathbf{r}$, otherwise
letting go of a moving clump drops it instead of throwing it (PR-7). Measured before the
fix: 4 of 24 bodies carried momentum; after: 24 of 24
([../../activity_log.md](../../activity_log.md) I-31).

**ATT-6c** *(P0)* — Absorbed shapes are appended **after** the core's own colliders.
Offset every index by the core's own shape count, or a break removes the wrong shape and
eventually deletes the core's collider (I-30).

**ATT-6** *(P0 — promoted)* — On latch, **recentre the body's pose before creating the
constraint**, and zero its velocity. Also recentre the assembly so the clump's drifting
centre of mass does not fight the camera and controls (R-2).

> **Promoted from P1 to P0 by measurement.** A body arriving at capture speed (~6 m/s)
> momentarily overlaps the core. Creating the constraint in that pose **freezes the
> overlap permanently** — the joint holds it there forever. Measured: penetration events
> at 48 bodies went from 52 (no latching) to **3594** (latching without ATT-6) to **16**
> (latching with it). Without ATT-6, latching makes interpenetration *worse* than not
> latching at all ([../../activity_log.md](../../activity_log.md) I-19).

## 4. Break

**ATT-7** *(P0)* — Three break triggers: player field drop, polarity reversal, or an
impulse above the break force.

**ATT-8** *(P0)* — **Detach is predictable, not random.** Given identical initial
conditions, the break threshold reproduces within tolerance across 100 trials. No
stochastic term in the break predicate.

**ATT-9** *(P0)* — On break, the body returns to Released, then Free on the next tick,
and MagnetoForce resumes on it. There is no hysteresis-free flutter: a body must not
latch and break on alternating ticks. Enforce a minimum dwell time in each state.

## 5. Compound vs. constraints — open decision

PR-6 permits either. They differ materially:

| | Compound shape | Constraints |
|---|---|---|
| Contact cost | One body, cheap as the clump grows | N bodies + N joints, cost grows |
| Break | Requires rebuilding the compound | Destroy one joint |
| Partial break | Awkward | Natural |
| Inertia | Exact, recomputed on rebuild | Solver-approximated |

**ATT-Q1 — ANSWERED 2026-08-23, on measured cost as required.** Fixed constraints do
**not** scale. Forty bodies joined to the core form one large constraint island that
Jolt solves as a unit: physics p95 **12.55 ms against a 5 ms budget on an M3 desktop**,
spiking 7.7–12.6 ms across runs while p50 stayed ~2 ms. MagnetoForce itself was 23 us —
the cost is entirely solver-side.

**Compound shapes are required, and are now the default.** Implemented and measured,
same scene and seed, two runs each:

| Mode | physics p50 | physics p95 |
|---|---|---|
| Constraint | 1.56 – 1.96 ms | 4.00 – 6.84 ms |
| **Compound** | **0.73 – 0.74 ms** | **1.64 – 1.65 ms** |

~2.5× on p50, ~3–4× on p95, and **the variance collapses** — compound p95 varied by
0.01 ms across runs, constraint by 2.8 ms. For a 60 FPS target that matters as much as
the mean.

Constraints are retained as `attach_mode = Constraint` for the growing edge of a clump
and anything that must break individually, so the hybrid this question anticipated is
still available. See [../../activity_log.md](../../activity_log.md) I-24, I-26, I-27.

## 6. Events

The subsystem emits `latched`, `broken`, and `budget-culled` events for VFX, audio,
and the debug overlay. Events are drained by the host each tick; the subsystem never
calls into presentation code.

## 7. Acceptance

- **Phase 1 exit:** the player can build a small clump, reverse polarity, and throw it.
- PR-6: measured mass and inertia change as expected after latching a heavy plate.
- PR-7: break threshold reproduces across 100 identical trials.
- No flutter: no body changes latch state more than once per N ticks under any input.

## 8. Open items

- **ATT-Q2.** Minimum dwell time for ATT-9 is unspecified.
- **ATT-Q3 — answered on desktop (PERF-8 sweep).** With compound absorption the cost is
  sub-linear: 8 → 64 bodies costs 2.1× p50 and 3.4× p95, because the clump stays one
  body. p95 runs 1.26 / 1.32 / 2.12 / **4.25 ms** at 8 / 16 / 32 / 64 against a 5 ms
  budget, and transient overlap shows no trend with N. **No bound is needed up to 64 on
  desktop**; 64 sits at 85% of budget, so that is the desktop ceiling and a slower device
  will need less. The real answer is a device measurement, and the sweep is the fixture
  that produces it.
- *(superseded)* Maximum clump size unbounded. **Largely answered.** Without latching
  the field sustained only ~4–12 bodies before breaching slop. **With latching plus
  ATT-6, settled penetration is zero at every density tested up to 48** and clamp
  activation falls from 100% to 2.6%. The gate's 32-body assumption looks safe *provided
  latching works*. Residual: only arrival-transient overlap remains (ATT-Q5).
- **ATT-Q5.** Transient overlap during a ~6 m/s impact still exceeds slop before the
  constraint exists. **The accept branch is now safe**: the PARAM-11 body-size floor
  bounds overlap at 30% of half-extent, well clear of the ~50% point where the solver can
  resolve the wrong way. What remains is wording — PR-5 says "zero interpenetration
  beyond solver slop", which no rigid-body engine satisfies on impact, so it should be
  reworded to bound *settled* penetration with transient overlap capped by PARAM-11.
  Reopening fine particulate would mean predictive latching instead. See activity_log
  I-20.
- **ATT-Q4.** Behaviour when a latched module is itself struck hard by a free body —
  does the impulse propagate to the whole compound, and does that break the right joint?
