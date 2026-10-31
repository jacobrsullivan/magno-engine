# DR-0001 — Resolutions for the Phase 0 blockers

**Status: APPROVED 2026-08-22 — folded into the governing artifacts.**
**Scope:** R-6, R-7, R-5, R-8 and Q-1 from [../risks.md](../risks.md) and
[../requirements.md](../requirements.md).

Five decisions, all approved as proposed. Each has been folded into the governing
artifact named in its *Lands in* line, and the corresponding risks are closed or
downgraded in [../risks.md](../risks.md).

This record is now history — **the governing artifacts are authoritative.** Read this
only for the reasoning behind a decision, never as current spec.

| ID | Resolves | Decision in one line |
|---|---|---|
| **D-1** | R-6 | Split evaluation from application; the injection path stops being an architectural choice |
| **D-2** | R-7 | Ship a derived parameter sheet with a designer falloff exponent; pull only the clamp regression forward |
| **D-3** | Q-1 | Name devices by spec floor, pin two physical units, measure after thermal soak |
| **D-4** | R-5 | Add a static pre-built clump to the Phase 0 gate; re-split the frame budget 1 ms / 5 ms |
| **D-5** | R-8 | Adopt the simplified drag form; the lost glyphs become moot |

---

## D-1 — Injection interface *(resolves R-6)*

### Decision

**Separate force *evaluation* from force *application*, and treat only the evaluation
as architecture.**

1. MagnetoForce keeps its own contiguous struct-of-arrays mirror of body state — pose,
   velocity, material parameters — refreshed each tick from the Jolt broadphase overlap
   result.
2. `MagnetoStep()` runs as a pure function over that mirror. This is the SIMD loop. No
   Godot types, no nodes, no RIDs inside it. It stays headlessly testable, matching
   [../architecture.md](../architecture.md) §6.
3. Application is a separate flat loop over the output arrays, writing through
   `PhysicsServer3D` body force/torque calls keyed by RID — server level, no per-node
   dispatch.
4. The `_integrate_forces` path is retained behind a debug flag as a reference
   implementation to A/B the fast path against.

### Rationale

The proposal's apparent contradiction dissolves once the two halves are separated. The
expensive part is evaluation: $O(E \cdot N)$ over emitters × bodies, vectorizable,
and it wants contiguous data. The application is $O(N)$ cheap writes, and costs roughly
the same whichever API delivers them.

`_integrate_forces` is a bad *evaluation* home — you get one body at a time, so there
is nothing to vectorize. It is a perfectly fine *application* home. The proposal wasn't
wrong twice; it was describing two different steps as if they were one.

### Consequences

- **The decision becomes reversible.** The pure-function boundary means the application
  path can be swapped without touching the solver. This is the main reason to approve
  it now: it converts a blocking, expensive-to-reverse decision into a non-blocking,
  cheap one.
- One new cost to watch: refreshing the SoA mirror reads pose and velocity per body.
  Mitigate by reading from the broadphase result, which already touches those bodies.
- Adds a debug-only code path to maintain.

### If wrong

If server-direct application turns out slower than node callbacks — unlikely, but
measurable — swap step 3 for the debug path in Phase 0. Nothing else moves.

### Verify

Phase 0 measures both paths at 64 bodies and keeps the faster. Record the number.

**Lands in:** [../architecture.md](../architecture.md) §4 (replaces the open fork),
[../subsystems/field-solver.md](../subsystems/field-solver.md) FS-12.
**Closes R-6.**

---

## D-2 — Parameter defaults *(resolves R-7)*

### Decision

**Adopt the derived starting sheet below, and pull only TWIN-4 (clamp regression)
forward to Phase 0 — not the whole offline twin.**

The durable artifact is the **derivation rule** in each row. The numbers will move
during tuning; the rules are what stop them from being arbitrary.

#### Scale choices

Game units, not steel. Densities here are arcade numbers and deliberately unphysical.

| Quantity | Value |
|---|---|
| Core radius $r_{\mathrm{core}}$ | 0.5 m |
| Core mass | 20 kg |
| Standard cube | 0.2 m side, 2 kg |
| Physics step $\Delta t$ | 1/60 s |

#### Derived parameters

| Parameter | Value | Derivation rule |
|---|---|---|
| Force clamp $F_{\max}$ (FS-4) | **72 N** | $m \cdot d_{\mathrm{slop}} / \Delta t^{2}$ with $d_{\mathrm{slop}} = 0.01$ m — the field may never move a body more than one contact-slop in one step |
| Peak acceleration | 36 m/s² ≈ 3.7 g | Consequence of the above |
| $R_{\mathrm{latch}}$ | **0.75 m** | $r_{\mathrm{core}} + r_{\mathrm{obj}} + \text{margin} = 0.5 + 0.15 + 0.10$ |
| $\delta$ (FS-3 inset) | **0.05 m** | $\tfrac{1}{2}$ of the smallest object half-extent |
| Two-pole baseline | **1.0 m** | Poles on the sphere surface, $\pm r_{\mathrm{core}}$ along $\hat{\mathbf{m}}$ |
| $R_{\mathrm{near}}$ | **3.0 m** | 3 × source size — where the dipole approximation becomes honest |
| $R_{\mathrm{field}}$ | **4.0 m** | 8 × core radius; see the falloff finding below |
| Falloff exponent $p$ | **2.0** | Designer parameter, *not* physical. See below. |
| $m_{\mathrm{sat}}$ | derived | The moment at which $|\mathbf{F}| = F_{\max}$ at $r = R_{\mathrm{latch}}$ |
| $\chi$ | derived | Set so saturation is reached at $\approx 1.5 \times R_{\mathrm{latch}}$ at full player strength |
| $\sigma$ (conductive) | derived | A ring entering at 3 m/s loses half its speed over 1 m |
| Break impulse | $1.0 \times m \cdot v_{\mathrm{ref}}$, $v_{\mathrm{ref}} = 4$ m/s | A hit that would change body velocity by more than 4 m/s breaks the latch |
| Attract / repel / align gains | 1.0 / 1.0 / 0.5 | Align starts low; torque reads as stronger than it is |

Two cross-checks worth noting. The clamp derived from contact slop (72 N, 3.7 g) lands
in the same place as an independent "3–5 g at contact feels right" target — two
unrelated routes agreeing is weak evidence the scale is sane. And defining
$m_{\mathrm{sat}}$ *from* $F_{\max}$ makes saturation and clamp consistent by
construction, so the clamp stays a safety net rather than the everyday limiter. A clamp
that is always active means the model is fighting itself.

### The falloff finding — why $p$ is a designer parameter

Gradient force goes as $\nabla(\mathbf{m}\cdot\mathbf{B})$ with $B \propto r^{-3}$,
so **force falls as $r^{-4}$**. Run the numbers on the proposal's implied field radius:

| Falloff | Force at $R_{\mathrm{field}}$ vs. at $R_{\mathrm{latch}}$ | Capture time from the edge |
|---|---|---|
| Physical $p = 4$ | $(0.75/4)^{4} \approx 1/800$ | ~12 s — the field's outer region is dead |
| Designer $p = 2$ | $(0.75/4)^{2} \approx 1/28$ | ~2 s — plays |

At $p = 4$ a cube at the field edge accelerates at ~0.04 m/s². It never arrives. **Most
of a physically-falling-off field is cosmetic**, which is a gameplay failure, not a
tuning problem.

PR-11 already anticipates this — it lists **falloff** as a designer-authored game
number. So: apply a tunable exponent $p$ to force *magnitude* in the far and mid
bands, and retain the physical $r^{-4}$ only inside $R_{\mathrm{near}}$, where the
singularity and the alignment behaviour actually matter. Arcade where it is invisible,
physical where it is felt.

### Second finding — the two-pole model is the primary path

With poles on the sphere surface, the source is 1.0 m across, so the point-dipole
approximation is only honest beyond ~3.0 m — while the field only extends to 4.0 m.
**The two-pole band (0.75–3.0 m) covers the overwhelming majority of playable field
volume.**

This inverts FS-6's framing, which treats two-pole as a near-contact special case
("the last few centimetres"). It should be the **default model**, with the point dipole
as a far-field optimization applied to a thin outer shell — or dropped entirely if
profiling says the branch costs more than it saves.

### Consequences

- Phase 0 starts with numbers instead of a blank sheet, which is the difference between
  a two-week Phase 0 and a six-week one.
- Only TWIN-4 moves forward. TWIN-2 (full Magpylib fitting) and TWIN-3 (LUT bakes) stay
  in Phase 3. This is much lighter than "pull the offline twin forward" and unblocks in
  days rather than weeks.
- FS-6 needs rewriting to make two-pole primary.
- Adds a non-physical parameter to a system marketed on plausible physics — consistent
  with A-4 and R-4, but it should be a conscious acceptance, not a slide.

### If wrong

Every number is data-asset authored (AUTH-3), so being wrong costs a retune, not a
rebuild. The falloff exponent is the only structural piece; if $p$ proves unnecessary,
setting $p = 4$ recovers pure physical behaviour.

**Lands in:** new `docs/subsystems/parameters.md`,
[../subsystems/field-solver.md](../subsystems/field-solver.md) FS-6 and FS-Q1,
[../subsystems/offline-twin.md](../subsystems/offline-twin.md) §5.
**Closes R-7. Downgrades FS-Q1, FS-Q3, MAT-Q1.**

---

## D-3 — Target devices *(resolves Q-1)*

### Decision

**Specify the gate by a spec floor, then pin two physical units that meet it.** A model
name alone ages badly; a spec floor with named exemplars does not.

**Floor:** a device whose *sustained* (post-throttle) CPU and GPU throughput is at or
below the 30th percentile of the active install base at launch, on the oldest OS
version the project supports.

**Pinned units — confirm availability before purchase:**

| Slot | Proposed | Why |
|---|---|---|
| iOS floor | **iPhone SE (3rd gen, A15)** | The proposal names "current iPhone SE class". Still widely held, and conservative — the devices that replaced the SE line are faster, so passing on SE-3 passes on them |
| Android floor | **A Snapdragon 7-series mid-ranger, current-generation** | Per the proposal. Pick by what is actually purchasable this quarter |

I can't verify 2026 model availability or current Snapdragon 7-series part numbers from
here — **treat the Android slot as "buy one this week and write its exact model into
[../performance.md](../performance.md)"**, not as a settled name.

**Protocol additions:**

1. Both units live on a desk, not in a lab queue. A gate you have to book is a gate you
   skip.
2. Measurement follows PERF-1..PERF-5: on device, release build, **after a 20-minute
   thermal soak**, reporting p95 frame time.
3. The editor and the dev Mac are never valid gate measurements.
4. If the team already owns something slower than the floor, use that instead. The
   oldest device on hand beats the ideal device you have to order.

### Consequences

- PR-8 becomes testable, which is the entire point.
- Small hardware spend, immediate.
- The floor definition needs one revisit at launch.

**Lands in:** [../performance.md](../performance.md) §2 and PERF-Q1,
[../requirements.md](../requirements.md) Q-1.
**Closes Q-1.**

---

## D-4 — Gate coverage and budget split *(resolves R-5)*

### Decision

**Two changes, both cheap.**

**(a) Add a second Phase 0 exit criterion using a hand-authored static clump.**

Measuring compound-assembly solver cost does **not** require the latch system. Author a
32-body compound in the scene by hand and measure it. The Phase 0 gate becomes:

> 1. 40 ferro cubes slam into the core at 60 FPS without explosions. *(unchanged)*
> 2. A hand-authored 32-body static compound, plus 40 free cubes, holds 60 FPS.

This closes the gap where Phase 0 passes while never testing the expensive case — at
the cost of one authored scene and no new systems.

**(b) Re-split the frame budget from 2 ms / 4 ms to 1 ms / 5 ms.**

Total stays at 6 ms. At the v1 cap the field solve is 8 × 64 ≈ 512 closed-form dipole
evaluations, which is nowhere near 2 ms — likely one to two orders of magnitude under.
Meanwhile the solver carries the growing-clump cost that nothing currently budgets.
Move the slack to where the risk is.

### Consequences

- Phase 0 tests the half of the system that actually threatens the frame.
- MagnetoForce gets a tighter budget it should comfortably meet; if it can't, that is
  worth learning in Phase 0 rather than Phase 2.
- One extra authored scene, kept as a permanent perf regression fixture.

### If wrong

If the 1 ms proves genuinely tight once emitters and materials land, move the boundary
back. The 6 ms total is the real constraint; the internal split is bookkeeping.

**Lands in:** [../performance.md](../performance.md) §1, §3 and PERF-8, PERF-Q2;
[../subsystems/attachment.md](../subsystems/attachment.md) ATT-Q3.
**Downgrades R-5 to medium.**

---

## D-5 — Conductive drag law *(resolves R-8)*

### Decision

**Adopt the simplified runtime form and stop trying to recover the lost glyphs:**

$$
\mathbf{F} = -\sigma V |\mathbf{B}|^{2} \mathbf{v}_{\perp}
$$

where $\mathbf{v}_{\perp}$ is the velocity component perpendicular to $\mathbf{B}$.

### Rationale

This is algebraically identical to the standard eddy form. Induced current density is
$\mathbf{J} = \sigma(\mathbf{v} \times \mathbf{B})$, and the force density
$\mathbf{J} \times \mathbf{B} = \sigma(\mathbf{v}\times\mathbf{B})\times\mathbf{B}$
expands via $(\mathbf{a}\times\mathbf{b})\times\mathbf{c} = \mathbf{b}(\mathbf{c}\cdot\mathbf{a}) - \mathbf{a}(\mathbf{c}\cdot\mathbf{b})$ to exactly
$-\sigma|\mathbf{B}|^{2}\mathbf{v}_{\perp}$.

The simplified form is cheaper (one dot product and one scale, no double cross
product), obviously a drag by inspection, and it is what PR-10 actually asks for —
"velocity-dependent drag in the field". Whatever the original glyphs said, this is the
form that should ship.

> **Correction to what I filed earlier.** My first reconstruction wrote
> $\mathbf{F} \propto -\sigma(\mathbf{v}\times\mathbf{B})\times\mathbf{B}$. That sign is
> wrong: it expands to $+\sigma|\mathbf{B}|^{2}\mathbf{v}_{\perp}$, an anti-drag that
> would accelerate conductors until the clamp caught them. The correct cross-product
> form carries **no** leading minus. The three docs have been corrected; this is exactly
> the failure mode R-8 existed to catch.

### Consequences

- R-8 no longer needs an author archaeology session — only a sanity read.
- Slightly cheaper per conductive body.
- The other four reconstructions were high-confidence and are unaffected.

**Lands in:** [../subsystems/materials.md](../subsystems/materials.md) §2,
[../subsystems/field-solver.md](../subsystems/field-solver.md) §7.
**Closes R-8.**

---

## Approval

| ID | Decision | Status | Landed in |
|---|---|---|---|
| D-1 | Split evaluation from application; server-direct writes | Approved | [architecture.md](../architecture.md) §4, FS-12/FS-12a |
| D-2 | Derived parameter sheet + designer falloff exponent $p$ | Approved | **new** [subsystems/parameters.md](../subsystems/parameters.md), FS-7b, TWIN sequencing |
| D-2b | Two-pole primary, point dipole the optimization | Approved | FS-6, FS-7a, field-solver §3 |
| D-3 | Spec-floor device definition + pin two units | Approved | [performance.md](../performance.md) §2a |
| D-4a | Static-clump criterion in the Phase 0 gate | Approved | [performance.md](../performance.md) §3, PERF-12 |
| D-4b | Re-split frame budget to 1 ms / 5 ms | Approved | [performance.md](../performance.md) §1 |
| D-5 | Simplified conductive drag form | Approved | [subsystems/materials.md](../subsystems/materials.md) §5 |

**Phase 0 is unblocked**, and sequenced in
[implementation-plan.md](../implementation-plan.md). Two actions carry forward out of these decisions rather than
being complete on approval:

1. **Buy the Android device** and write its exact model into
   [performance.md](../performance.md) §2a (D-3).
2. **Land the three derived numbers** — $\chi$, $m_{\mathrm{sat}}$, $\sigma$ — which
   have rules but not yet values (PARAM-Q1).

**Deliberately not decided here:** Q-2 / ATT-Q1 (compound vs. constraints) stays a
Phase 1 measurement, per the existing decision to settle it on data rather than
preference.
