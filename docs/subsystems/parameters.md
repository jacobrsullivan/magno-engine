# Subsystem — Parameters

**Parent:** [../architecture.md](../architecture.md) Layer 3.
**Satisfies:** PR-11, and supplies the starting values every other subsystem needs.
**Origin:** [../decisions/0001-phase-0-blockers.md](../decisions/0001-phase-0-blockers.md) D-2 (approved).

## 1. Principle

**The derivation rule is the artifact. The number is a starting value.**

Every parameter below is authored as a game number *(PR-11)* and will move during
tuning. What must not move without a recorded decision is the *rule* that produced it —
the rule is what stops a retune from becoming a random walk.

**PARAM-1** *(P0)* — Every parameter in §3 has a derivation rule. A parameter with no
rule is not tunable, it is arbitrary, and it does not belong in this table.

**PARAM-2** *(P1)* — Parameters live in a data asset, not in code
([authoring-and-debug.md](authoring-and-debug.md) AUTH-3). Retuning never requires a
GDExtension rebuild.

## 2. Scale choices

Game units, not steel. The densities implied here are arcade numbers and deliberately
unphysical *(A-4)*.

| Quantity | Value |
|---|---|
| Core radius $r_{\mathrm{core}}$ | 0.5 m |
| Core mass | 20 kg |
| Standard cube | **0.3 m side**, 2 kg — the PARAM-11 floor (§6) |
| Physics step $\Delta t$ | 1/60 s |

## 3. Derived parameters

| Parameter | Start | Derivation rule |
|---|---|---|
| Force clamp $F_{\max}$ (FS-4) | **72 N** | Peak-acceleration target: 3.7 g on the reference body. **Not** a solver-authority limit — see §4 |
| Peak acceleration | 36 m/s² ≈ 3.7 g | Consequence of $F_{\max}$ |
| Torque clamp $\tau_{\max}$ | **10.8 N·m** | $F_{\max} \times r_{\mathrm{obj,ref}}$ — a clamped force acting at the body's extent. Validated 2026-08-28 by permanent magnets in the soak: worst 10.800 over 188,660 samples |
| $R_{\mathrm{latch}}$ | **0.75 m** | $r_{\mathrm{core}} + r_{\mathrm{obj}} + \text{margin} = 0.5 + 0.15 + 0.10$ |
| $\delta$ (FS-3 inset) | **0.05 m** | $\tfrac{1}{2}$ of the smallest object half-extent |
| Two-pole baseline | **1.0 m** | Poles on the sphere surface, $\pm r_{\mathrm{core}}$ along $\hat{\mathbf{m}}$ |
| $R_{\mathrm{near}}$ | **3.0 m** | 3 × source size — where the dipole approximation becomes honest |
| $R_{\mathrm{field}}$ | **4.0 m** | 8 × core radius |
| $R_{\mathrm{phys}}$ | **1.125 m** | $1.5 \times R_{\mathrm{latch}}$ — the physical-falloff boundary, coinciding with saturation onset. **Not** $R_{\mathrm{near}}$; see §5 |
| Falloff exponent $p$ | **2.0** | Designer target effective exponent. Non-physical. See §5 |
| Falloff compensation | **4.48** | Solved by `magnetoforce/tools/fit_params` from the *measured* physical exponent |
| $\mathrm{moment}_{\max}$ | **100** (game units) | Player full-strength moment. Free scale anchor; the derived rows are fitted against it |
| $m_{\mathrm{sat}}$ | **1.904e6** | The moment at which $\lvert\mathbf{F}\rvert = F_{\max}$ at $r = R_{\mathrm{latch}}$. Solved, not guessed |
| $\chi$ | **1.654e7** | Saturation reached at $\approx 1.5 \times R_{\mathrm{latch}}$ at full player strength. Solved |
| $\sigma$ (conductive) | derived | A ring entering at 3 m/s loses half its speed over 1 m |
| Break impulse | $1.0 \times m\,v_{\mathrm{ref}}$, $v_{\mathrm{ref}} = 4$ m/s | A hit that would change body velocity by more than $v_{\mathrm{ref}}$ breaks the latch |
| Attract / repel / align gains | 1.0 / 1.0 / **0.5** | Align starts low; torque reads as stronger than it is |

## 4. Two rules worth understanding

### The clamp is a gameplay limit, not a solver limit

**PARAM-3** *(P0)* — $F_{\max}$ is set by the **peak-acceleration target**: 3.7 g on
the reference body (72 N on 2 kg), inside the "3–5 g at contact feels right" band.

> **Corrected 2026-08-23 by measurement.** This rule previously derived $F_{\max}$ from
> contact slop as $m \cdot d_{\mathrm{slop}} / \Delta t^{2}$, treating it as the concrete
> form of "clamp below contact-solver authority". **That premise is false.** The 0a.2
> probe measured Jolt holding **10 MN with 0.17 mm peak penetration** — steady-state
> solver authority is ~138,000× the clamp, because a constant force is re-resolved every
> step and does not accumulate displacement.
>
> The *number* survives unchanged at 72 N; only its justification moved. The
> gameplay-acceleration argument was previously the cross-check and is now the primary
> rule. See [../../activity_log.md](../../activity_log.md) I-12.

**PARAM-3a** *(P0)* — **Continuous collision detection is load-bearing and mandatory**
for every body that can enter the field. Measured in 0a.2: a **100 N** force tunnels a
2 cm collider without CCD; **10 MN** does not tunnel with it. PR-1 already mandates CCD
for the core; this extends it to all field-eligible dynamic bodies, and it is the single
mitigation doing the most work against R-1. See activity_log I-13.

### Saturation is defined from the clamp

**PARAM-4** *(P0)* — $m_{\mathrm{sat}}$ is set so that force reaches $F_{\max}$ exactly
at $R_{\mathrm{latch}}$.

This makes saturation and clamp consistent by construction, so the clamp stays a
**safety net rather than the everyday limiter**. A clamp that is active in normal play
means the model is fighting itself, and the symptom is mushy, uniform-feeling
attraction — every body pulling at exactly the same capped force regardless of mass or
distance.

**PARAM-5** *(P1)* — The debug overlay reports clamp activation rate. Sustained
activation above a few percent in normal play is a tuning bug
([authoring-and-debug.md](authoring-and-debug.md) AUTH-5).

**Measured 2026-08-23: activation tracks body density, not tuning.** 3.8% at 4 bodies
(inside the rule), 9.1% at 12, 12.7% at 24, **100% at 48**. Bodies pile just outside
$R_{\mathrm{latch}}$ where force equals $F_{\max}$ by construction (PARAM-4), so a
dense un-latched pile pins the clamp permanently. Read PARAM-5 as a *sparse-field*
rule; in a pile, high activation is the pile-up telling you latching is not keeping up
([../../activity_log.md](../../activity_log.md) I-18).

## 5. Falloff shaping — a deliberate departure from physics

### Physical falloff is *not* $r^{-4}$

An earlier version of this section computed the falloff argument assuming force falls
as $r^{-4}$. That holds for a **fixed** moment. Phase 0's only material is
**ferromagnetic**, whose moment is *induced* — $\mathbf{m} \propto \mathbf{B}$ — so
$\mathbf{F} \sim \nabla(B^2) \sim r^{-7}$.

Measured on the implemented model (`magnetoforce`, shaping disabled):

| Band | Measured exponent |
|---|---|
| 0.8–1.0 m (saturated) | $r^{-2.81}$ |
| 1.0–1.2 m | $r^{-4.03}$ |
| 1.2–1.5 m | $r^{-6.02}$ |
| 2.0–2.5 m | $r^{-6.62}$ |
| 3.0–3.5 m | $r^{-6.81}$ |

The exponent is not a constant — it runs from ~2.8 (saturated, near the core) to ~6.8
(unsaturated, far out). **The "outer field is dead" problem is considerably worse than
first documented**, and it applies to the only material Phase 0 ships.

### The shaping boundary is not $R_{\mathrm{near}}$

$R_{\mathrm{near}}$ is the **field-model LOD boundary** — 3 × source size, where the
point-dipole approximation becomes honest. Where *physical falloff* should stop is a
different question with a different answer. Conflating them put the shaping in a 3.0–4.0 m
shell while the untouched $r^{-6.5}$ band covered 0.75–3.0 m, i.e. essentially the whole
playable field.

**$R_{\mathrm{phys}} = 1.5 \times R_{\mathrm{latch}} = 1.125$ m** is the shaping
boundary, chosen to coincide with saturation onset: inside it the body is saturated and
the force is physical; outside it the body is unsaturated and the force is shaped.

**PARAM-6** *(P0)* — Beyond $R_{\mathrm{phys}}$, force **magnitude** is multiplied by
$(r/R_{\mathrm{phys}})^{c}$, where $c$ is solved so the result follows the designer's
target exponent $p$. Direction stays physical.

**PARAM-6a** *(P0)* — The shaping is applied to force magnitude, **never** by rescaling
$\mathbf{B}$. Rescaling $\mathbf{B}$ leaves it continuous but makes its *gradient*
discontinuous, and force is a gradient — this produced a 47% force jump at the boundary
when first implemented. Applying the factor to magnitude makes FS-7 continuity hold by
construction, since the factor is exactly 1 at $R_{\mathrm{phys}}$.

**PARAM-6b** *(P0)* — $c$ is **solved from the measured exponent**, never assumed.
`magnetoforce/tools/fit_params` measures it; a change to the material model or the
source geometry changes it and requires a re-fit.

**PARAM-7** *(P0)* — Physical falloff is retained inside $R_{\mathrm{phys}}$, where the
singularity and alignment behaviour are felt. **Arcade where it is invisible, physical
where it is felt.**

**PARAM-8** *(P1)* — $p$ is exposed in the debug overlay. It is the most load-bearing
non-physical number in the system, and reviewers will ask *(R-4)*.

### Result

With the fitted sheet, the reference 0.3 m / 2 kg cube sees:

| $r$ | $\lvert F \rvert$ | acceleration |
|---|---|---|
| 0.76 m (just outside latch) | 69.7 N | 3.55 g |
| 1.125 m ($R_{\mathrm{phys}}$) | 22.7 N | 1.16 g |
| 2.00 m | 8.6 N | 0.44 g |
| 4.00 m ($R_{\mathrm{field}}$) | 1.8 N | 0.09 g |

**Capture time from the field edge: 2.20 s**, against the ~2 s design target. Impact
speed at $R_{\mathrm{latch}}$: 6.06 m/s.

Setting the compensation to zero recovers pure physical behaviour, so this is reversible.

## 6. Scale, and the body-size floor

Three quantities are coupled and cannot be tuned independently. Recording the coupling
here because it is not obvious, and the intuition "only relative size matters" is half
true in a way that costs a design pillar.

### The coupling

| Quantity | Scales as | Consequence |
|---|---|---|
| Visual read (debris vs core) | $r$ | Relative — big core makes debris look fine |
| **Contact overlap margin** | absolute | Depends on body size and impact speed, *not* on core size |
| **Mass ratio (ATT-4)** | $r^{3}$ | Core mass grows cubically while the body stays 2 kg |

Because looks scale as $r$ and mass as $r^{3}$, **scaling the core cannot buy a finer
visual without destroying the pickup mechanic.** Measured:

| Core radius | Impact speed | Overlap (% of half-extent) | Body/core mass | Capture |
|---|---|---|---|---|
| **0.5 m** | 5.1 m/s | 26% | **10%** | 5.6 s |
| 1.0 m | 6.9 m/s | 35% | 1.25% | 2.4 s |
| 2.0 m | 9.1 m/s | 46% | 0.16% | 1.2 s |
| 5.0 m | 2.5 m/s | 12% | 0.01% | 3.9 s |
| 10 m | 0.3 m/s | 1% | 0.00% | 28 s |

**ATT-4 dies between a 1 m and a 2 m core.** At 2 m a latched body changes the assembly's
mass by 0.16% — unfeelable. The proposal's fantasy is that objects "lock on and then
change how the field behaves", and ATT-4 states it directly: *a core that picks up a
steel plate must feel heavier and off-axis*. That beat does not survive an upscale.

Overlap also gets **worse before better** — 26% → 46% by a 2 m core. It only improves at
5–10 m because the field there is too weak to accelerate anything (capture 28 s).

**PARAM-12** *(P0)* — **Core radius is fixed at 0.5 m.** It is the only value where
overlap margin, mass ratio and capture time are simultaneously healthy. Changing it is a
decision, not a retune (PARAM-9), and requires re-deriving this whole table.

**PARAM-13** *(P0)* — **Field reach is absolute, not proportional to the core.**
$R_{\mathrm{field}} = R_{\mathrm{latch}} + 3.25\ \mathrm{m}$. Scaling reach with the
core drives impact speed up as $\sqrt{\text{reach}}$ and capture time past playability
(24 s at a 2 m core, 886 s at 5 m).

### The body-size floor

Overlap is a **sampling artifact**, essentially independent of body size: a body arriving
at $v$ overlaps by roughly half a step of travel regardless of how big it is. What
changes is the *ratio* to its own half-extent — and past ~50% the contact solver can
resolve the wrong way and push a body through instead of out.

> **PARAM-11 was FALSIFIED by the 0d slice on 2026-08-23. It is now advisory only.**
> The derivation below models a *single* body arriving, and concludes that a larger body
> has proportionally more margin. In a dense pile the opposite holds — measured
> **0.30 m → 17% overlap, 0.45 m → 55%** — because larger bodies fit fewer per shell,
> so the pile forms more layers and the inner layer carries more load. **Packing
> dominates the sampling argument and runs the other way.** Do not use this to size
> bodies. The CI check reports rather than enforces. See
> [../../activity_log.md](../../activity_log.md) I-23.

**PARAM-11** *(advisory)* — Every dynamic body's half-extent should satisfy

$$
h_{\min} \;\ge\; \frac{0.45 \, v_{\mathrm{impact}} \, \Delta t}{k_{\max}},
\qquad k_{\max} = \tfrac{1}{3}
$$

At today's $v_{\mathrm{impact}} = 6.06$ m/s and $\Delta t = 1/60$ s this gives
$h_{\min} = 0.15$ m — a **0.3 m minimum cube side**, at 30% of half-extent.

**Write the rule, not the number.** $v_{\mathrm{impact}}$ rises when permanent magnets
land (dipole–dipole closes faster at short range), and $\Delta t$ halves if the tick
rate ever goes to 120 Hz. A hardcoded 0.3 m would silently stop being correct.

**PARAM-14** *(P1)* — The bound is **reported** in CI, not enforced — enforcing a
falsified rule is worse than having none. PARAM-12 and PARAM-13 *are* enforced, since
those rest on independent evidence (the mass-ratio and capture-time tables above, which
0d did not contradict).

### The cost this was thought to accept — now reopened

A 0.3 m floor was taken to mean debris is chunky and fine particulate is off the menu.
**That justification is gone with PARAM-11.** Smaller bodies measured *better* on both
overlap and frame time, so overlap does not forbid particulate.

What does constrain it is **solver cost**: more, smaller bodies mean more contacts and
more constraint work, and 0d already blows the solver budget at 40 bodies (I-24). So
particulate is bounded by performance, not by penetration — a different limit, and one
nobody has measured. A-3 and R-9 are reopened accordingly.

The 0.3 m reference body stands as a *measured good value*, not as a derived floor.

**Get density from count, not contrast.** PR-8 budgets 200 bodies present; 200 chunks
swarming a 1 m core reads as a swarm. This is also how Katamari gets its density —
objects comparable in size to the ball, many of them.

If a fine-particulate look later proves essential, the alternative is **predictive
latching** (create the constraint a step before contact), not a smaller floor. That
trades complexity for the visual and weakens ATT-8 determinism. See ATT-Q5.

## 6a. The five fixed shapes (A-3, PARAM-Q2)

Sized 2026-08-23. Densities are arcade numbers *(A-4)*, chosen for feel rather than
material realism.

| # | Shape | Dimensions | Mass | Shortest half-extent | Role |
|---|---|---|---|---|---|
| 1 | **Cube** | 0.30 m | 2.0 kg | 0.15 m | Reference debris; everything else is fitted against it |
| 2 | **Slab** | 0.60 × 0.60 × 0.30 m | 4.0 kg | 0.15 m | The "steel plate" ATT-4 names — large inertia change on latch |
| 3 | **Rod** | 0.30 × 0.30 × 0.90 m | 3.0 kg | 0.15 m | Elongated; strongest alignment read for permanent magnets |
| 4 | **Ball** | r = 0.20 m | 1.5 kg | 0.20 m | Rolls, no alignment preference; the "easy" pickup |
| 5 | **Ring** | 0.50 m outer, 0.30 m section | 2.5 kg | 0.15 m | The copper ring — reserved for conductive in Phase 2 |

**Every shape holds a shortest half-extent of ≥ 0.15 m.** Not because PARAM-11 demands it
— that rule is falsified for piles — but because the single-body sampling argument *does*
still bite on **thin** shapes, and it is the one place it survives:

**PARAM-15** *(P0)* — The advisory floor applies to a shape's **shortest** half-extent,
not its bounding radius. A body arriving at ~9 m/s overlaps by ~4.5 cm regardless of how
large it is overall, so a 0.10 m-thick plate (0.05 m half-extent) would overlap by ~90%
of its own thickness and the solver could resolve through it. That is why the slab is
0.30 m thick rather than a realistic sheet.

**PARAM-Q2 is closed.** What remains is tuning masses to feel, which is a retune.

## 7. Change control

**PARAM-9** *(P1)* — Changing a value is a retune and needs no ceremony. Changing a
**rule** in §3 is a decision and gets recorded in
[../decisions/](../decisions/).

**PARAM-10** *(P1)* — The clamp regression (TWIN-4) runs against this sheet in CI, so a
retune that violates FS-4 fails the build rather than shipping
([offline-twin.md](offline-twin.md)).

## 8. Open items

- ~~**PARAM-Q1.** The derived rows have rules but not numbers.~~ **Closed for ferro**
  by `magnetoforce/tools/fit_params` (0b.3): $m_{\mathrm{sat}}$ and $\chi$ are solved
  directly from the PARAM-4 rules — no offline twin needed to invert two closed-form
  expressions. $\sigma$ remains open until conductive materials land in Phase 2.
- ~~**PARAM-Q4.** $\tau_{\max}$ derived but unvalidated.~~ **Closed 2026-08-23**: half
  the randomised soak now runs permanent magnets, worst $|\boldsymbol{\tau}|$ = 10.800
  against the 10.8 cap over 188,660 samples. Original note: $\tau_{\max}$ is **derived but unvalidated**. Ferromagnetic
  bodies produce zero alignment torque by construction — the induced moment is parallel
  to $\mathbf{B}$, so $\boldsymbol{\tau} = \mathbf{m}\times\mathbf{B} = 0$ — so
  nothing in Phase 0 exercises it. Re-run the soak with permanent magnets in Phase 1
  before trusting it. `gain_align` is likewise inert in Phase 0.
- ~~**PARAM-Q2.** Only the standard cube is scaled.~~ **Closed 2026-08-23** — all five
  shapes sized in §6a and checked in CI. Original note: Only the standard cube is scaled. The other four fixed shapes *(A-3)*
  need their volume and mass entries before Phase 1 — now **subject to the PARAM-11
  floor** (§6), so none may be smaller than 0.3 m on its shortest axis.
- **PARAM-Q3.** $v_{\mathrm{ref}} = 4$ m/s for break is a pure guess with no supporting
  rule — and there is now **evidence it is wrong**. The fitted sheet gives a capture
  impact speed of **6.06 m/s** at $R_{\mathrm{latch}}$, so a body arriving under normal
  attraction would exceed the break threshold on contact and latch-then-instantly-break.
  Settle in Phase 1 against measured impact speeds, not a guess.
