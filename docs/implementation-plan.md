# MagnetoCore — Implementation Plan

**Status: Phase 0 CLOSED on desktop 2026-08-23, and both criteria pass on an iPhone 15
(A16) release build 2026-10-31** ([performance.md](performance.md) §2b). PERF-7 still
needs a floor-class device; the A16 is above the pinned floor. Full record: `activity_log.md`.

| Step | Status |
|---|---|
| 0a.1 | **Done** — Godot 4.7.2 installed, Jolt confirmed as the backend, project runs headless |
| **0a.2** | **Done (desktop).** Solver authority ≥ 10 MN; CCD is the load-bearing mitigation. Falsified PARAM-3's derivation |
| **0a.3** | **Measured (desktop), criterion NOT satisfied.** p95 0.776/1.166 ms with ~4.3× headroom — a warning, not a pass. Needs the pinned device |
| **0b.1–0b.3** | **Done.** 3 defects found, all in specs rather than code |
| **0c.1** | **Done.** GDExtension builds and loads; applied force matches `MagnetoStep()` exactly (5120 checks, 0 mismatches). FS-5 contact predicate added |
| **0c.2** | **Done.** Server-direct **1.50x faster** than node callbacks; total 28 us p95 vs a 1000 us budget. D-1 confirmed by measurement |
| **0c.3** | **Conditionally passes (desktop)** after latching was pulled forward. Settled penetration zero at all densities; clamp activation 100% → 2.6%. Arrival-transient overlap still exceeds slop — owner decision pending (I-20) |
| Phase 1 latch | **Pulled forward and implemented** to test 0c.3's hypothesis. ATT-2 state machine, ATT-3/7/8/9 predicates, ATT-5 6DOF constraints, ATT-6 promoted to P0 |
| **0d.1** | **Done.** Player strength/polarity/axis control (PR-2) + frame-time HUD (AUTH-8) in `game/scenes/gate_0d.tscn` |
| **0d.2** | **Done.** Falloff shaping and the parameter sheet fitted; reference body corrected to 0.3 m |
| **0d.3** | **PASS (desktop).** Criterion 1: physics p95 **3.30 ms vs a 5 ms budget**, PR-5 5a–5e all pass. Criterion 2: p95 **3.02 ms**. Zero errors, zero warnings. **Device run still required — PERF-7 not satisfied** |

**Phase 0 is complete as an exercise, and the gate fails — which is the gate working.**
Exit criterion 1 was run for the first time in 0d and surfaced two things no earlier step
could: PARAM-11 is falsified as a design rule (I-23), and fixed constraints do not scale
(I-24), which answers ATT-Q1 on measured cost. The pre-agreed response for a frame-time
failure is *reduce body count, radius, or solver islands* — solver islands is the lever,
and compound shapes are the fix. That is Phase 1 work.

**0c.3 failed, then latching was pulled forward from Phase 1 to test the hypothesis
directly — and it held.** Clamp activation fell from 100% to 2.6% and settled
penetration is zero at every density up to 48 bodies. This confirms latching is
load-bearing for R-1, not merely a gameplay feature (ATT-0), and it promoted ATT-6 from
P1 to P0 along the way. See `activity_log.md` I-18, I-19.

**One decision is outstanding (I-20):** the passing verdict rests on a criterion changed
mid-experiment — *settled* penetration rather than any penetration. Transient overlap
during a ~6 m/s impact still exceeds the literal PR-5 wording.

Everything else achievable without the pinned iOS device is done.
**Governs:** build order, step size, and how much testing each step earns.
What to build: [requirements.md](requirements.md). How it fits together:
[architecture.md](architecture.md).

## 1. Two rules

**Risk-ordered, not feature-ordered.** [risks.md](risks.md) R-1 — the dipole
singularity at contact — is the only critical open risk. A feature-ordered plan
discovers it last, after weeks of work that becomes worthless if the answer is bad.
Every step below is chosen to retire the largest remaining unknown for the least work.

**Spike first, harden only what survives.**

| | Spike | Build |
|---|---|---|
| Purpose | Answer one question | Code that stays |
| Output | A number or a go/no-go | A feature |
| Tests | None. The answer is the output. | The one test that would catch a real regression |
| After | Delete it, keep the number | Keep it |

Most of Phase 0 is spikes. Do not unit-test a spike, and do not build abstractions
inside one.

## 2. Step size and timeboxes

Every step is **≤ 2 days and ends in a number or a go/no-go.** If a step blows its
timebox, that is information — stop and say so rather than pushing through. An
overrunning spike usually means the question was wrong.

## 3. Phase 0

Roughly 15–18 working days end to end. Steps 0a and 0b are independent and parallelise.

### 0a — Measure the ceiling *(no field code)*

Pure Godot + Jolt. If this fails, no field engineering is wasted.

| Step | Kind | Box | Output |
|---|---|---|---|
| **0a.1** Godot 4.x + Jolt project, empty scene, running on the pinned iOS device | Build | 1d | It launches on device |
| **0a.2** Contact-authority probe: two bodies in contact, ramp a synthetic force, find where penetration exceeds slop | **Spike** | 1d | **One number** — the real ceiling FS-4 clamps against (`game/scenes/probe_contact_authority.tscn`, measured ≥ 10 MN) |
| **0a.3** Static clump: hand-authored 32-body compound + 40 free cubes, post-thermal-soak | Build | 1d | Frame time. **Phase 0 exit criterion 2** (`game/scenes/static_clump.tscn`) |

0a.2 replaces the *derived* assumption in PARAM-3 with a measured value. Keep the scene
file and the number; no harness, no abstraction.
0a.3 stays permanently as the perf regression fixture (PERF-12).

**Retires:** R-5, and the PARAM-3 assumption.

### 0b — Headless field core *(no Godot, no device)*

This step exists because D-1 made `MagnetoStep()` a pure function. Build and hammer the
field model with no engine and no frame budget.

| Step | Kind | Box | Output |
|---|---|---|---|
| **0b.1** `MagnetoStep()`: **two-pole only**, ferro only, hardcoded constants | Build | 2d | Forces point the right way and fall off |
| **0b.2** FS-3..FS-5 hardening + randomised soak against 0a.2's measured ceiling | Build | 2d | **Go/no-go on the model half of R-1** |
| **0b.3** Parameter sheet loaded from data; fit $\chi$, $m_{\mathrm{sat}}$, $\sigma$ | Build | 1d | PARAM-Q1 closed; TWIN-4 green in CI |

**Start with two-pole only — no point-dipole band, no LOD branching.** FS-7a already
permits deleting the dipole shell outright, so do not build it until profiling asks for
it. Same for the falloff exponent: R-1 is a near-field problem, so leave $p$ at its
default until 0d.

**Tests here, and no more:** a handful of analytic sanity cases in 0b.1 (direction,
falloff, symmetry), the randomised soak in 0b.2, one CI regression in 0b.3. The soak
*is* the test — do not also unit-test its internals.

**Retires:** the model half of R-1, the R-7 residual. **Done 2026-08-22** — all three
steps pass (46 + 800,326 + 13 checks).
**Does not retire:** whether Jolt survives those forces. That is 0c.

**What 0b actually cost and returned.** Three defects, all in the *specifications*
rather than the code, all caught before any engine integration existed: FS-7 continuity
broken by rescaling B, the core moment missing from the parameter sheet entirely, and
the physical falloff exponent being ~6.5 rather than the 4 the docs assumed. The
headless-first sequencing paid for itself on first use.

### 0c — Integration and the real R-1 test

| Step | Kind | Box | Output |
|---|---|---|---|
| **0c.1** SoA mirror from the Jolt broadphase; server-direct application; 8 bodies, no player control. **Must add the FS-5 contact predicate** — 0b suppresses on radius alone (activity_log I-9) | Build | 2d | One assert: applied forces match `MagnetoStep()` output |
| **0c.2** A/B the two application paths at 64 bodies | **Spike** | 0.5d | **One number.** Keep the faster (R-6 residual) |
| **0c.3** PR-5 soak on device: max field, permanent contact, 10 min, post-thermal-soak | Build | 2d | **Go/no-go on R-1** |

**Retires:** R-1, or fires the §5 fallback.

### 0d — Slice and gate

| Step | Kind | Box | Output |
|---|---|---|---|
| **0d.1** Player strength/polarity/axis (PR-2) + frame-time HUD (AUTH-8) | Build | 2d | Playable |
| **0d.2** Tune to feel; introduce the falloff exponent $p$ (FS-7b) | Build | 2d | A parameter sheet someone enjoyed tuning |
| **0d.3** Both exit criteria, both pinned devices, release build, 20-min soak, p95 | — | 1d | **The gate** |

No Phase 1 work starts until the gate passes (PERF-7).

## 4. Pre-agreed responses

A gate with no agreed response to failure is theatre. Decided now, while nobody is
invested in the outcome.

| If | Then |
|---|---|
| Measured ceiling (0a.2) < derived $F_{\max}$ = 72 N | Lower $F_{\max}$ to the measured value; $m_{\mathrm{sat}}$ follows automatically (PARAM-4). A retune, not a redesign. |
| Static clump fails at 32 bodies | Cap clump size. ATT-Q3 answered early and becomes a design constraint; bias ATT-Q1 toward compound-over-constraints. |
| Clamp is active in normal play | Tuning bug per PARAM-5. Re-derive before touching the model. |
| Clamping is *fragile* — discontinuities, or forces pinned at the clamp across wide $r$ | Fire the §5 fallback. |
| On-device soak fails but headless passed | The fault is in the **coupling, not the field math**. Look at tick ordering (steps 3–4 against the contact solve), not the equations. **Fired 2026-08-23** — diagnosis confirmed coupling: accumulated stack pressure, not the equations. |
| Soak penetration scales with body count | Not a force-magnitude problem. Latching is the relief valve; bound simultaneous un-latched bodies, or taper force by local density. Do **not** reach for the §5 fallback — clamping is working. |
| Gate criterion 1 fails on frame time | Reduce body count, radius, or solver islands. **Never add fidelity.** **Fired and resolved 2026-08-23** — solver islands was the lever; compound shapes took p95 from 12.55 ms to 1.64 ms (ATT-Q1, I-24). |
| A/B shows node callbacks faster | Swap the application path. Cheap by construction — that is what D-1 bought. |
| Any step blows its timebox | Stop and report. Do not push through. |

## 5. Structural fallback for R-1 *(approved)*

If clamping a divergent function proves fragile, the fix is not a better clamp — it is
**not being divergent in the first place.**

Replace $F = \mathrm{clamp}(\text{divergent}(r),\, F_{\max})$ with
$F(r) = F_{\max}\, g(r)$, where $g$ is smooth, follows the physical falloff outside
$R_{\mathrm{near}}$, peaks near $R_{\mathrm{latch}}$, and ramps to zero as $r$
approaches contact.

**Bounded by construction.** No clamp can activate, so there is no discontinuity to tune
and no dependence on getting the clamp exactly right.

Cost: less physically motivated. [risks.md](risks.md) R-4 already accepted that trade
for the falloff exponent, and A-4 is explicit that arcade-plausible beats
accurate-and-unstable.

**Do not adopt pre-emptively.** Clamping is simpler and may hold. Trigger is 0b.2 or
0c.3 failing per §4.

## 6. Later phases — risk hooks only

Content stays as in [requirements.md](requirements.md). These are the risk items that
must ride along:

- **Phase 1 (latch/materials) — DONE on desktop 2026-08-23.** Exit criterion passes:
  build a clump (21/24 latched), feel it get heavier (20 → 62 kg, ATT-4), reverse
  polarity without flinging ferro (MAT-4), throw it (21 breaks, 24/24 carrying momentum,
  PR-7). Permanent magnets implemented (MAT-6), which finally validated $\tau_{\max}$.
  PERF-8 sweep run and **ATT-Q3 answered** — sub-linear cost to 64 bodies. ATT-Q1 was
  answered in Phase 0. **Still outstanding: playtest R-2 (clump handling feel) — needs a
  human, not a headless run, and ATT-4 now creates exactly the condition R-2 warns about.**

- **Phase 2 (modules) — DONE on desktop 2026-08-28.** Exit criterion passes: iron plate
  (+1.81 m, latches), copper ring (+0.00 m — never attracted), bar magnet attracting or
  repelling purely by orientation (+1.67 / −36.56 m). Conductive and diamagnetic
  implemented; $\sigma$ fitted, so **every parameter now has a derivation**. Emitter
  budget enforced and profiled — **R-3 was over-weighted** (1.36× at the cap, not 9×).
  R-9 closed on measurement. **Still outstanding: surface material class and falloff in
  UI (R-4) — needs a rendered overlay, not a headless run.**
- **Phase 3 (verbs/fidelity) — DONE on desktop 2026-08-28.** Pulse and AC implemented as
  pure modulation of $\mathbf{m}(t)$; pulse peaks at exactly the configured gain (3.00×)
  and AC is clamped before use so an out-of-range frequency cannot alias (FS-17).
  Magpylib LUT bake done for real — 64 KB, axisymmetric, **refusal path verified against
  tampering, truncation, bad magic, bad version and a missing file** (TWIN-6). TWIN-2a
  confirms the arcade model is directionally honest ($r^{-3.31}$ vs $r^{-3.06}$).
  **Still outstanding: the device lab.**

## 7. Not in Phase 0

No latching. No materials beyond ferromagnetic. No modules or extra emitters. No
point-dipole LOD band. No pulse or AC. No LUT bake. No field VFX. No art. No audio. No
third device. No determinism work.

## 8. Open items

- **PLAN-Q1.** 0a and 0b parallelise cleanly; team size is unstated and changes the
  calendar by about a week.
- **PLAN-Q2.** 0a.2 measures one mass ratio. The clamp may need to be mass-relative
  rather than absolute — cheap to check during 0a, awkward later.
- **PLAN-Q3.** No budget line for the field VFX pass, which on a mid-range GPU may cost
  more than the whole physics solve (PERF-Q3). Out of Phase 0 scope, but do not leave it
  unmeasured past Phase 2.
