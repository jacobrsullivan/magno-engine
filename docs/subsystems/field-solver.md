# Subsystem — Field Solver

**Parent:** [../architecture.md](../architecture.md) Layer 3.
**Satisfies:** PR-4, PR-5, PR-9, PR-13.
**Owns:** field evaluation, near-field LOD, force/torque softening, emitter budget.

## 1. Core field model

The spherical core is a controllable dipole $\mathbf{m}(t)$ at its centre, optionally
represented as a North/South pole pair on the sphere surface when objects are close.

Far-field induction of an ideal dipole:

$$
\mathbf{B}(\mathbf{r}) = \frac{\mu_0}{4\pi}\,\frac{3(\mathbf{m}\cdot\hat{\mathbf{r}})\hat{\mathbf{r}} - \mathbf{m}}{r^{3}}
$$

falling as $r^{-3}$. Inter-pole mechanical force is approximated as inverse-square
Coulomb force between magnetic charges. This split — dipole far, pole-pair near — is
the same one a real-time dipole visualiser uses to integrate force and torque at 60 FPS
with Euler–Cromer.

The player controls magnitude $|\mathbf{m}|$, sign (polarity), and axis
$\hat{\mathbf{m}}$. Pulse and AC modes modulate $\mathbf{m}(t)$ *(PR-13)*.

**FS-1** *(P0)* — The solver evaluates $\mathbf{B}$ and $\nabla B$ at one sample point
per body, at the body origin, plus a designer scale factor. No multi-sample
integration over body volume in v1.

**FS-2** *(P0)* — Player field parameters take effect on the tick they change.

## 2. The contact singularity — the must-fix

Point dipoles diverge as $r \to 0$. At fridge-magnet scale, dipole–dipole forces at
collision produce penetration and instability. **This is the primary numerical risk of
the whole project** — see [../risks.md](../risks.md) R-1.

Four hardening rules, all P0, all non-negotiable:

**FS-3** — Evaluate at an effective radius, never the mathematical origin:

$$
r_{\mathrm{eff}} = \max\!\left(r,\; r_{\mathrm{core}} + r_{\mathrm{obj}} - \delta\right)
$$

**FS-4** — Clamp $|\mathbf{F}|$ and $|\boldsymbol{\tau}|$ to a multiple of the contact
solver's likely restoring force. The field must never out-authority the contact solver.

**FS-5** — Inside the latch radius, **stop** applying singular attraction and hand the
body to the constraint/compound system. The field and the constraint never both pull
the same body. See [attachment.md](attachment.md).

**FS-6** — **The two-pole (finite baseline) source is the primary model.** The point
dipole is a far-field optimization, not the default. See §3 — at this project's scale
the two-pole band covers the overwhelming majority of playable field volume, so the
dipole applies only to a thin outer shell. *(Revised by
[../decisions/0001-phase-0-blockers.md](../decisions/0001-phase-0-blockers.md) D-2b;
the original framing treated two-pole as a near-contact special case.)*

**FS-4a** *(P0)* — **Measured 2026-08-23 and closed.** The 0a.2 contact-authority probe
found Jolt holding **10 MN with 0.17 mm peak penetration** — ~138,000× the clamp. The
clamp is therefore safely below solver authority by five orders of magnitude, and
$F_{\max}$ stays at 72 N, re-grounded as a gameplay-acceleration limit
([parameters.md](parameters.md) PARAM-3).

**FS-4b** *(P0)* — Every body that can enter the field must have **continuous collision
detection enabled**. Without it a 100 N force tunnels a 2 cm collider; with it 10 MN does
not (PARAM-3a). CCD, not the clamp, is the mitigation carrying most of the weight
against R-1.

*Verification:* two stages. The headless randomised soak
([../implementation-plan.md](../implementation-plan.md) 0b.2) proves the model cannot
emit a force above the measured ceiling. The PR-5 on-device soak (0c.3) — maximum field,
bodies in permanent contact, ten minutes — proves the contact solver survives it: zero
NaNs, zero interpenetration beyond slop, zero velocity spikes.

*If clamping proves fragile*, an approved fallback replaces the clamped divergence with
a force profile bounded by construction — see
[../implementation-plan.md](../implementation-plan.md) §5 and [../risks.md](../risks.md)
R-1. Do not adopt it pre-emptively.

## 3. Near-field LOD

| Distance band | Start radius | Model |
|---|---|---|
| $r > R_{\mathrm{near}}$ | > 3.0 m | Point dipole — **optimization only** |

| $R_{\mathrm{latch}} < r \le R_{\mathrm{near}}$ | 0.75–3.0 m | **Two-pole pair on the sphere — the primary path** |
| $r \le R_{\mathrm{latch}}$ and contacting | ≤ 0.75 m | Constraint takes over; field attraction suppressed |

Radii from [parameters.md](parameters.md) §3. **$R_{\mathrm{field}}$ is absolute**
($R_{\mathrm{latch}} + 3.25$ m), not a multiple of the core radius — scaling reach with
the core drives impact speed up as $\sqrt{\text{reach}}$ and pushes capture time past
playability (PARAM-13, [parameters.md](parameters.md) §6).

**The point-dipole band is thin.** With poles on the sphere surface the source is 1.0 m
across, so the dipole approximation is only honest beyond ~3.0 m — while
$R_{\mathrm{field}}$ is 4.0 m. The dipole therefore applies to a 3.0–4.0 m shell and
nothing else.

**FS-7** *(P0)* — Band transitions are continuous in force magnitude. A body crossing
$R_{\mathrm{near}}$ must not receive a force discontinuity large enough to be visible.

**FS-7a** *(P1)* — If profiling shows the branch costs more than the dipole saves,
**delete the dipole band** and run two-pole everywhere. That is a permitted
simplification, not a regression.

**FS-7c** *(P0)* — **Build two-pole first and alone.** The dipole band is not built in
Phase 0 at all ([../implementation-plan.md](../implementation-plan.md) 0b.1); add it
only if profiling asks.

### Falloff exponent

**FS-7b** *(P0)* — Force **magnitude** beyond $R_{\mathrm{phys}}$ is shaped toward a
tunable target exponent $p$ (default 2.0). Direction stays physical. Inside
$R_{\mathrm{phys}}$ the falloff is fully physical. Rationale and measured numbers:
[parameters.md](parameters.md) §5.

**Two corrections from the 0b.2 soak, now folded in** (activity_log I-4, I-6):

1. **The shaping boundary is $R_{\mathrm{phys}}$ (1.125 m), not $R_{\mathrm{near}}$.**
   $R_{\mathrm{near}}$ is the field-model LOD boundary; where physical falloff should
   stop is an unrelated question. Conflating them shaped a thin outer shell while
   leaving the whole playable band untouched.
2. **Shape force magnitude, never $\mathbf{B}$.** Rescaling $\mathbf{B}$ keeps it
   continuous but breaks the continuity of its *gradient* — and force is a gradient.
   That produced a 47% force discontinuity at the boundary. Shaping magnitude makes FS-7
   hold by construction.

**FS-7d** *(P0)* — Physical falloff for **induced** (soft-ferro) bodies is $r^{-7}$, not
$r^{-4}$: the moment scales with $\mathbf{B}$, so $\mathbf{F} \sim \nabla(B^2)$.
Measured 2.8 → 6.8 across the band. The compensation exponent is **solved from the
measured value**, never assumed — re-fit whenever the material model or source geometry
changes.

## 4. Evaluation budget

**FS-8** *(P0)* — Default is **one source** (the core), giving $O(N)$ over bodies in
the radius.

**FS-9** *(P0)* — Spatial queries come from the Jolt broadphase. Do not write a second
broadphase.

**FS-10** *(P0)* — Skip sleeping bodies outside the radius.

**FS-11** *(P0)* — Field visualisation is a GPU debug/VFX pass and is **not** part of
the force solve.

**FS-12** *(P0)* — The hot loop does not allocate. It is a tight SIMD loop over
MagnetoForce's own contiguous SoA mirror of the overlap list, not a scene-graph walk.

**FS-12a** *(P0)* — Evaluation and application are separate: `MagnetoStep()` is a pure
function over the mirror, and force application is a flat loop afterwards. See
[../architecture.md](../architecture.md) §4 — decided, and **measured in 0c.2:
server-direct application is 1.50x faster than node callbacks**, total MagnetoForce cost
28 us p95 against a 1000 us budget.

**FS-12b** *(P0)* — FS-12 binds the **Godot wrapper** as much as the solver. Query
objects (`SphereShape3D`, `PhysicsShapeQueryParameters3D`) are built once in `_ready()`
and the mirror vectors are reserved up front. Instantiating them per tick violated FS-12
*and* crashed Godot at shutdown ([../../activity_log.md](../../activity_log.md) I-16) —
a class of bug the headless tests structurally cannot catch.

## 5. Emitter budget

Latched modules can become extra field sources or modifiers — concentrate, extend,
pulse, damp *(PR-9)*. Cost is $O(EN)$ in emitters × bodies, so the emitter count is
capped, not merely discouraged.

**FS-13** *(P0)* — Hard cap $E_{\max} = 8$ for v1. **Implemented and verified 2026-08-28:**
supplying 12 emitters with a cap of 8 produces bit-identical field to supplying exactly 8.
A cap that can be exceeded is not a cap.

**FS-14** *(P1)* — **Implemented.** Modules beyond the cap keep their collision mass and
stay visually attached, but contribute **zero** field. `Out::emitters_active` and
`Out::emitters_culled` report the outcome every tick, so overflow is deterministic and
visible, never a silent degradation.

**FS-15** *(P1)* — **Implemented.** Admission follows latch order, so the same clump
always yields the same active set and cannot flicker between emitter configurations.
Verified deterministic across repeated calls.

> The proposal quotes both "8 hard cap in v1" and "8 (P0) / 16 (P1)". This spec takes
> **8** as the v1 cap. 16 is deferred and has no performance budget behind it.
> ([../requirements.md](../requirements.md) Q-4.)

## 6. Modulation modes

**FS-16** *(P2)* — **Implemented 2026-08-28.** DC (constant), pulse (impulse envelope)
and low-frequency AC, all as modulation of $\mathbf{m}(t)$. No Maxwell solve, and no
special handling elsewhere in the solver — `FieldAt` consumes the modulated moment and
everything downstream follows.

Pulse uses $1 + (g-1)\,u\,e^{1-u}$ with $u = t/\tau$, which peaks at exactly 1.0 when
$t = \tau$, so `pulse_gain` is the honest peak multiplier rather than an approximation.
Measured 3.00× against a configured 3.0.

**FS-16a** *(P2)* — **AC cannot drive a latched body.** ATT-2 suppresses all field force
once a constraint owns it, so "spin-up" is a verb for things the player has *not* caught
yet. Correct and intended, but it reads as "AC does nothing" if you test it on a body
that has already latched.

**FS-17** *(P2)* — **Implemented.** AC frequency is clamped to `ac_freq_max` (8 Hz, i.e.
7.5 samples per cycle) **before use**, so an out-of-range authored value is bounded rather
than aliasing against the fixed 60 Hz step. Verified by zero-crossing count over exactly
one second: a requested 400 Hz produces the same count as the ceiling, not an arbitrary
aliased frequency.

> Counting crossings has a trap worth recording. Over exactly one second at $f$ Hz the
> zeros fall at $t = n/(2f)$ for $n = 0 \ldots 2f$, so there are $2f-1$ **interior**
> crossings — the endpoints are zeros but not crossings. And never sample a periodic
> signal at a multiple of its own period; every sample lands on a zero and the signal
> looks dead ([../../activity_log.md](../../activity_log.md) I-34, I-36).

## 7. Reconstructed equations *(R)*

Five equation images in the source proposal were truncated mid-expression during
export. The following were reconstructed from surrounding context and physics
convention.

The conductive drag row is **closed**: rather than recover the lost glyphs, the project
adopts the simplified runtime form directly
([../decisions/0001-phase-0-blockers.md](../decisions/0001-phase-0-blockers.md) D-5,
[materials.md](materials.md) §5). The remaining four are high-confidence and need only
a sanity read.

> **Superseded reconstruction.** An earlier draft of this table wrote the drag law as
> $\mathbf{F} \propto -\sigma(\mathbf{v}\times\mathbf{B})\times\mathbf{B}$. That
> sign is wrong — it expands to $+\sigma\lvert\mathbf{B}\rvert^{2}\mathbf{v}_{\perp}$,
> an anti-drag that accelerates conductors until the clamp catches them. The correct
> cross-product form carries no leading minus.

| Where | Reconstructed as | Confidence |
|---|---|---|
| Permanent-magnet torque | $\boldsymbol{\tau} = \mathbf{m} \times \mathbf{B}$ | High — standard, and the gap fits one glyph |
| Conductive drag | $\mathbf{F} = -\sigma V \lvert\mathbf{B}\rvert^{2} \mathbf{v}_{\perp}$ | **Settled** — recovery abandoned, simplified form adopted (D-5) |
| LOD band 1 | $r > R_{\mathrm{near}}$ | High — self-consistent across the three bands |
| LOD band 2 | $R_{\mathrm{latch}} < r \le R_{\mathrm{near}}$ | High |
| LOD band 3 | $r \le R_{\mathrm{latch}}$ | High |

## 8. Open items

- ~~**FS-Q1.** No numeric defaults for $R_{\mathrm{near}}$, $\delta$, the FS-4 clamp.~~
  **Closed** by [parameters.md](parameters.md) (D-2).
- ~~**FS-Q2.** Confirm the reconstructed conductive drag law with the author.~~
  **Closed** by D-5 — the simplified form is adopted regardless of the original.
- ~~**FS-Q3.** Two-pole baseline separation unspecified.~~ **Closed** — poles sit on the
  sphere surface, baseline $2 r_{\mathrm{core}} = 1.0$ m
  ([parameters.md](parameters.md) §3).
- **FS-Q4.** *(new)* Decide in Phase 0 whether the point-dipole band earns its branch,
  per FS-7a.
