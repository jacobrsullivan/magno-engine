# Subsystem — Material Classes

**Parent:** [../architecture.md](../architecture.md) Layer 3.
**Satisfies:** PR-3, PR-10.
**Owns:** per-class force/torque models and latch eligibility.

## 1. Principle

**Material classes are the design, not an approximation to apologise for.** Soft iron
does not reverse under reversed polarity; a permanent magnet does. That asymmetry is a
gameplay verb, and it must be surfaced to the player, not hidden or "corrected".

**MAT-1** *(P0)* — Every dynamic body carries exactly one class. There is no blending,
no partial membership, no runtime reclassification.

## 2. The five classes

| Class | Runtime model | Game feel | Can latch |
|---|---|---|---|
| **Ferromagnetic** | Induced moment along $\mathbf{B}$, clamped by saturation; force from the field gradient | Always pulls toward the core; no reverse-polarity fling | Yes |
| **Permanent magnet** | Dipole–dipole force $+\ \boldsymbol{\tau} = \mathbf{m} \times \mathbf{B}$ *(R)* | Attracts or repels; tries to snap-align | Yes, polarity-dependent |
| **Conductive** | Drag $\mathbf{F} = -\sigma V \lvert\mathbf{B}\rvert^{2} \mathbf{v}_{\perp}$ — see §5. **No attraction term** | Never pulled in; only resists crossing field lines | By contact only |
| **Diamagnetic** | Weak force down the gradient of $B^{2}$ | Subtle push-off; puzzle spice | No |
| **Inert** | Zero MagnetoForce | Props, architecture, non-magnetic loot | No |

*(R)* — reconstructed from a truncated source image; see
[field-solver.md](field-solver.md) §7. The conductive row is no longer marked *(R)*:
its runtime form is settled in §5.

## 3. Gradient force

For a homogeneously magnetized body the gradient force is

$$
\mathbf{F}_{g} = \nabla(\mathbf{m} \cdot \mathbf{B})
$$

**MAT-2** *(P0)* — The game uses this formula with **one sample at the body origin**
plus a designer scale. No volume integration.

## 4. Soft-ferromagnetic induced moment

Soft-ferromagnetic objects are **not** solved with Method of Moments in v1. The induced
moment is:

$$
\mathbf{m} = \mathrm{clamp}\!\left(\chi V \mathbf{B} / \mu_0,\; m_{\mathrm{sat}}\right)
$$

then $\mathbf{F} = \nabla(\mathbf{m} \cdot \mathbf{B})$.

That is the arcade stand-in for "metal, not a second magnet".

**MAT-3** *(P0)* — Saturation clamp $m_{\mathrm{sat}}$ is per-class and per-body,
authored as a game number *(PR-11)*.

**MAT-4** *(P0)* — Because the induced moment follows $\mathbf{B}$, reversing polarity
must **not** fling a ferromagnetic body. If it does, the sign is wrong somewhere.
This is the sharpest single test that the material model is wired correctly.
*(Implemented and tested — `magnetoforce/tests/test_analytic.cpp`.)*

**MAT-4c** *(P0)* — **Ferromagnetic bodies receive zero alignment torque, by
construction.** The induced moment is parallel to $\mathbf{B}$, so
$\boldsymbol{\tau} = \mathbf{m}\times\mathbf{B} = 0$ identically. This is correct
physics for isotropic soft ferro, not a defect. Consequences: `gain_align` is inert for
ferro, PR-4's "align is independently tunable" is **vacuous until permanent magnets land
in Phase 1** — now implemented, see MAT-6 — and $\tau_{\max}$ was unvalidated by any
Phase 0 test until permanent magnets landed (PARAM-Q4, now closed).

## 5. Conductive drag — the runtime form

**MAT-4a** *(P1)* — Conductive bodies use:

$$
\mathbf{F} = -\sigma V \lvert\mathbf{B}\rvert^{2} \mathbf{v}_{\perp}
$$

where $\mathbf{v}_{\perp}$ is the velocity component perpendicular to $\mathbf{B}$.

This is algebraically identical to the standard eddy form. Induced current density is
$\mathbf{J} = \sigma(\mathbf{v} \times \mathbf{B})$, and the force density
$\mathbf{J} \times \mathbf{B} = \sigma(\mathbf{v}\times\mathbf{B})\times\mathbf{B}$
expands via
$(\mathbf{a}\times\mathbf{b})\times\mathbf{c} = \mathbf{b}(\mathbf{c}\cdot\mathbf{a}) - \mathbf{a}(\mathbf{c}\cdot\mathbf{b})$
to exactly $-\sigma\lvert\mathbf{B}\rvert^{2}\mathbf{v}_{\perp}$.

The simplified form is preferred because it is cheaper — one dot product and one scale
instead of a double cross product — it is obviously a drag by inspection, and it is
what PR-10 actually asks for: "velocity-dependent drag in the field".

**MAT-4b** *(P1)* — Note the sign carefully. The cross-product form
$\sigma(\mathbf{v}\times\mathbf{B})\times\mathbf{B}$ carries **no** leading minus;
adding one produces an anti-drag that accelerates conductors until the clamp catches
them. If a copper ring speeds up in the field, this is the bug.

*(Settled by [../decisions/0001-phase-0-blockers.md](../decisions/0001-phase-0-blockers.md) D-5.)*

## 6. Per-class requirements

**MAT-5** *(P1)* — **Implemented 2026-08-28.** Conductive drag is velocity-dependent and
opposes motion through the field. It is an eddy-current *stand-in*, not an eddy solve.

**There is no attraction term at all.** A copper ring is never pulled toward the core; it
only resists crossing field lines. *Verified:* zero force at rest — the sharpest check
that it is not attracted — drag opposes motion across $\mathbf{B}$, **zero** drag moving
along $\mathbf{B}$ (where $\mathbf{v}_\perp$ vanishes), and drag scaling with speed.

$\sigma$ = **2.62712e13**, fitted by bisection through the real field: a ring entering at
3 m/s leaves at 1.50 m/s over 1 m. Bisection rather than a closed form because
$\mathbf{B}$ varies over the path.

**MAT-6** *(P1)* — **Implemented 2026-08-23.** A permanent magnet carries a **fixed**
moment that rotates with the body, not an induced one that follows $\mathbf{B}$. Two
consequences, both the point of the class: it can be **repelled** as well as attracted,
and $\boldsymbol{\tau} = \mathbf{m}\times\mathbf{B}$ is genuinely non-zero.

Authored as a local moment axis plus magnitude on the body; the host rotates it into
world space each tick, which is what makes the alignment read.

*Verified:* aligned attracts, anti-aligned repels at **equal magnitude**, perpendicular
moment gives maximum torque, parallel gives exactly zero. Saturation still caps the
magnitude so one authored magnet cannot out-shout the clamp budget.

**MAT-6a** *(P1)* — Permanent magnets are what validate $\tau_{\max}$. Half the
randomised soak now uses them: worst $|\boldsymbol{\tau}|$ = 10.800 N·m against the
10.8 cap across 188,660 samples, never exceeded. **PARAM-Q4 closed.**

**MAT-7** *(P1)* — **Implemented 2026-08-28.** Diamagnetic force is weak, down-gradient
($-\nabla B^{2}$), and must remain perceptible without ever dominating a scene. It is the
mirror of ferro: same gradient, opposite sign. *Verified:* pushed away from the core, and
asserted weaker than ferro at the same point.

**MAT-8** *(P0)* — Inert bodies take a zero-cost early-out. They are never evaluated,
only skipped.

## 7. Parameters

Per class, authored as game numbers, SI as debug only *(PR-11)*. Starting values and
their derivation rules live in [parameters.md](parameters.md).

| Parameter | Symbol | Notes |
|---|---|---|
| Susceptibility | $\chi$ | Ferro only |
| Saturation moment | $m_{\mathrm{sat}}$ | Ferro clamp |
| Volume | $V$ | From the five fixed shapes *(A-3)* |
| Conductivity scale | $\sigma$ | Conductive drag gain |
| Attract / repel / align gains | — | Independently tunable *(PR-4)* |

**MAT-9** *(P1)* — Five fixed shapes/sizes to begin *(A-3)*, so volume and inertia are
table lookups rather than runtime computation.

## 8. Acceptance

A single scene containing one body of each class, under identical field input, shows
five distinct and documented behaviours *(PR-3)*. This scene is the material-model
regression test and should exist from Phase 1 onward.

## 9. Open items

- ~~**MAT-Q1.** No numeric defaults exist for any parameter in this table.~~
  **Closed** by [parameters.md](parameters.md) (D-2). $\chi$, $m_{\mathrm{sat}}$ and
  $\sigma$ have derivation rules there; their numbers land in Phase 0
  (PARAM-Q1).
- **MAT-Q2.** Conductive latch behaviour is underspecified: copper is not attracted,
  so a copper ring can only join a clump by contact and friction. Confirm this is the
  intended feel before Phase 2 builds modules on it.
