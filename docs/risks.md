# MagnetoCore — Risk Register

**Governs:** the named ways this project fails, and what is being done about each.
R-1..R-4 are carried from [magnetocore-proposal.md](magnetocore-proposal.md).
R-5..R-8 were identified while distilling these artifacts and are **not** in the
original proposal.

**R-5..R-8 were resolved by
[decisions/0001-phase-0-blockers.md](decisions/0001-phase-0-blockers.md) (approved).**
R-6, R-7 and R-8 are closed; R-5 is downgraded to medium with a live mitigation. They
remain listed rather than deleted — a closed risk is still the reason a design looks
the way it does.

A risk without a trigger and an owner decision is a worry, not a risk.

---

## R-1 — Dipole singularity vs. contacts *(inherited)*

**Severity:** critical. This is the project's primary numerical risk.

**Why it is real.** Point dipoles diverge as $r \to 0$. Observed in robotics plugins:
fridge-magnet-scale dipole–dipole forces at collision produce penetration and
instability.

**Mitigation.** Soften, clamp, hand off to latch; never evaluate $1/r^{3}$ at contact.
Concretely: [subsystems/field-solver.md](subsystems/field-solver.md) FS-3 through FS-6.

**Fallback — approved, not yet triggered.** If clamping proves fragile, switch to a
force profile that is **bounded by construction**: $F(r) = F_{\max}\,g(r)$ with $g$
smooth and ramping to zero as $r$ approaches contact. No clamp can activate, so there
is no discontinuity to tune. Less physically motivated, but A-4 is explicit that
arcade-plausible beats accurate-and-unstable, and R-4 already accepted that trade for
the falloff exponent. Details and trigger conditions:
[implementation-plan.md](implementation-plan.md) §5.

**Do not adopt the fallback pre-emptively.** Clamping is simpler and may hold.

**Trigger.** Any NaN, tunnelling, or velocity spike in the PR-5 soak — or clamping
proving fragile in the headless soak (0b.2).

**Verification.** Retired in two halves: the headless soak (0b.2) proves the model
cannot *emit* an excessive force; the PR-5 on-device soak (0c.3) proves Jolt *survives*
it. The first is cheap and comes weeks earlier.

**Status 2026-08-23 (latching landed) — the coupling half is CLEAN in steady state.**
Latching was implemented and the soak re-run. Clamp activation fell from **100% to 2.6%**
at 48 bodies, and **settled penetration is zero at every density tested**. The relief
valve works exactly as the spec claimed.

Two conditions on that result. **ATT-6 is mandatory**: without pose-recentre-on-latch,
constraints freeze arrival overlap permanently and latching is *worse* than nothing
(3594 penetration events vs 52). And **arrival-transient overlap still exceeds slop**
during a ~6 m/s impact, so R-1 is not closed — it awaits the owner decision in
activity_log I-20 and the on-device soak.

**Status 2026-08-23 — R-1 holds on desktop across every configuration tested.** Zero
settled penetration in the 60-second slam-in with polarity reversals, in the 60-second
PR-5 soak at four densities, under both attach modes, and at two body sizes. Transient
overlap sits at 41–42% against an accepted 50% tripwire with ~2× margin to the physical
failure point (PR-5 5c).

**R-1 stays OPEN for one reason: none of it ran on the pinned device.** PERF-1 is explicit
that desktop is never a valid gate measurement, and the mechanism R-1 describes is
sensitive to solver behaviour under thermal load. The structural fallback was never
needed.

**Transient overlap was thought to be bounded by design.** The PARAM-11 body-size floor (0.3 m
minimum) holds arrival overlap at ~30% of a body's half-extent, clear of the ~50% point
where the contact solver can resolve the wrong way and push a body through. That makes
the accept branch of I-20 safe; what remains is rewording PR-5, which as written demands
something no rigid-body engine delivers on impact.

**Previous status (no latching) — FAILED.** The 0c.3 soak
breaches slop under stacked load: 52 penetration events at 48 bodies, worst 5.71 cm
against a 2 cm allowance. Penetration scales cleanly with body count — **0 events at 4
bodies, 52 at 48** — so the cause is *accumulated stack pressure*, not any single force
being too large. Each body pulls at a legitimate clamped 72 N; a pile transmits the sum
to the innermost layer.

**The relief valve is latching, which does not exist yet.** PR-6/FS-5 exist so
contacting bodies become constraints and stop being independently pushed, so a
latch-less build is the un-relieved worst case. **This makes Phase 1 latching
load-bearing for R-1, not merely a gameplay feature.**

At current parameters the field sustains roughly **4–12 un-latched bodies** before
breaching slop — far below the 32 the Phase 0 gate assumes.

**The structural fallback is NOT triggered.** Its condition is clamping proving
*fragile*; clamping is working correctly and the problem is aggregate load. Do not swap
the force profile for this.

**Status 2026-08-23 — the single-body mechanism is largely disproven.** The 0a.2 probe
measured Jolt holding **10 MN with 0.17 mm penetration** — steady-state solver authority
is ~138,000× the clamp, so "field forces overwhelm the contact solver" is not a
plausible failure mode at any force the clamped model can produce. The real tunnelling
lever turned out to be **CCD**: 100 N tunnels a 2 cm collider without it, 10 MN does not
with it (PARAM-3a, FS-4b).

**This is not grounds to close R-1.** That probe is one body against a *static* floor on
*desktop*. The regime that matters — several mutually magnetic *dynamic* bodies in
sustained contact on the pinned device — is untested. PR-5 / 0c.3 remains the real test.

**Status 2026-08-22 — the model half is RETIRED.** `MagnetoStep()` passes 200k
randomised configurations including contact-range radii and 2× maximum player strength:
zero non-finite outputs, zero clamp violations, no visible force discontinuity anywhere
in the live band. Nominal-play clamp activation is 0.00%, so the clamp is a safety net
rather than the everyday limiter (PARAM-5). The **coupling half remains open** and needs
0c.3 on device. The structural fallback was **not** needed — clamping held.

---

## R-2 — Compound inertia feels wrong *(inherited)*

**Severity:** high — a gameplay failure, not a crash.

**Why it is real.** The clump's centre of mass drifts as it grows; camera and controls
fight it.

**Mitigation.** Recentre pose on latch ([subsystems/attachment.md](subsystems/attachment.md)
ATT-6); scale player force with mass; optional "trim" assist.

**Trigger.** Playtest reports that a grown clump is unpleasant to steer.

---

## R-3 — $O(EN)$ blow-up with too many emitters *(inherited)*

**Severity:** medium — bounded by design.

**Why it is real.** Every attached magnet acts as a source, so cost scales with
emitters × bodies.

**Mitigation.** Hard cap $E_{\max} = 8$; leftover modules are collision mass only
(FS-13, FS-14).

**Trigger.** Any proposal to raise the cap to 16 without a fresh budget
([requirements.md](requirements.md) Q-4).

---

## R-4 — "Arcade" vs. "real magnetism" *(inherited)*

**Severity:** medium — a communication risk.

**Why it is real.** Soft iron does not reverse under reversed polarity; dipoles do.
Players and reviewers may read the difference as a bug.

**Mitigation.** Material classes **are the design**. Do not hide them — surface class
in UI, tutorialise the asymmetry
([subsystems/materials.md](subsystems/materials.md) §1).

---

## R-5 — The performance gate measures the cheap half *(DOWNGRADED — medium)*

**Severity:** ~~high~~ **medium**. Mitigated by D-4a; residual risk is that a 32-body
compound under-represents late-game clumps.

**Why it is real.** The budget counts 64 **free** bodies and 8 emitters — roughly 512
closed-form evaluations, which is cheap. The expensive case is Jolt resolving contacts
and constraints on a large **latched assembly**, and no budget line, requirement, or
Phase 0 exit criterion exercises it. Phase 0 has no latching at all, so the gate can
pass while the real cost is untested.

**Mitigation — applied.** Phase 0 gains a second exit criterion: a hand-authored
32-body static compound plus 40 free cubes must hold 60 FPS
([performance.md](performance.md) §3). This needs no new systems — the latch system is
not required to measure a compound. The frame budget was also re-split 1 ms / 5 ms to
put slack where the risk is (D-4b).

**Residual.** The clump-size *bound* is still open (ATT-Q3), and 32 bodies may
under-represent a late-game assembly. Extend to an 8/16/32/64 sweep in Phase 1
(PERF-8).

**Trigger.** First run of Phase 0 exit criterion 2.

---

## R-6 — The injection interface contradicts the performance model *(CLOSED)*

**Severity:** ~~high~~ — **closed** by D-1.

**Why it is real.** The proposal specifies injection via `_integrate_forces`, a
per-node callback, **and** specifies a tight SIMD loop over a contiguous overlap list.
Those are different architectures. Building the first and discovering it cannot meet
the second means rewriting the hot path after Phase 0.

**Resolution.** The contradiction dissolved rather than needing a winner: evaluation
and application are separate steps with different costs. Evaluation runs as a pure
function over a contiguous SoA mirror; application is a flat loop of server-level
writes; `_integrate_forces` is retained as a debug reference path. See
[architecture.md](architecture.md) §4.

**Why it closed rather than merely being decided.** The pure-function boundary makes
the application path swappable without touching the solver, so the choice is now a
Phase 0 measurement rather than an irreversible commitment.

**Residual.** The exact `PhysicsServer3D` entry points vary across Godot 4.x point
releases and must be verified against the pinned engine version. That is an
implementation detail, not a risk to the design.

---

## R-7 — No numeric defaults exist anywhere *(CLOSED)*

**Severity:** ~~high~~ — **closed** by D-2.

**Why it is real.** Every constant in the proposal is a symbol: $\chi$,
$m_{\mathrm{sat}}$, $\delta$, $R_{\mathrm{near}}$, $R_{\mathrm{latch}}$, the FS-4 clamp
multiple, break force, all gains. Not one has a starting value. Phase 0 is budgeted at
two weeks and begins with a blank parameter sheet; hand-tuning eight coupled constants
against an unstable near field is exactly how two weeks becomes six.

**Resolution.** [subsystems/parameters.md](subsystems/parameters.md) supplies a derived
starting sheet in which every value carries a derivation rule. Only TWIN-4 (clamp
regression) moved forward to Phase 0; TWIN-2 and TWIN-3 stayed put. Pulling the whole
offline twin forward was considered and rejected as weeks of work for something
parameters.md plus a CI guard delivered in days.

**Two findings fell out of the derivation**, both now folded into the specs:

- Physical $r^{-4}$ falloff makes the outer ~80% of the field imperceptible — capture
  from the field edge takes ~12 s. Hence the designer falloff exponent
  (parameters.md §5, FS-7b).
- The two-pole model covers the overwhelming majority of playable field volume, so it
  is the primary path and the point dipole is a thin-shell optimization (FS-6).

**Residual.** Three rows have rules but not yet numbers ($\chi$, $m_{\mathrm{sat}}$,
$\sigma$ — PARAM-Q1), and the break reference velocity is a guess with no rule behind
it (PARAM-Q3).

---

## R-8 — Five source equations were truncated *(CLOSED)*

**Severity:** low — **closed** by D-5. It did in fact catch a live error; see below.

**Why it is real.** Five equation images in the source export are clipped
mid-expression: the ink stops before the canvas ends. They have been reconstructed
from context and physics convention, at varying confidence — the conductive drag law
lost roughly seven glyphs and is the least certain.

**Resolution.** The conductive drag law is adopted directly in its simplified runtime
form $\mathbf{F} = -\sigma V \lvert\mathbf{B}\rvert^{2}\mathbf{v}_{\perp}$
([subsystems/materials.md](subsystems/materials.md) §5), so recovering the lost glyphs
is moot. The other four reconstructions are high-confidence and need only a sanity read.

**This risk paid for itself.** The first reconstruction filed against it carried a sign
error — $-\sigma(\mathbf{v}\times\mathbf{B})\times\mathbf{B}$ expands to
$+\sigma\lvert\mathbf{B}\rvert^{2}\mathbf{v}_{\perp}$, an anti-drag that would have
accelerated every conductive body until the clamp caught it. Caught and corrected
before any code existed. MAT-4b records the symptom to watch for.

**Residual.** The untouched original remains at
[archive/magnetocore-proposal-original.md](archive/magnetocore-proposal-original.md) if
anyone wants to attempt recovery for its own sake.

---

## Summary

| ID | Risk | Severity | Status |
|---|---|---|---|
| R-1 | Dipole singularity vs. contacts | **Critical** | Open — mitigation specified, verified by the PR-5 soak |
| R-2 | Compound inertia feels wrong | High | Open — mitigation specified (ATT-6) |
| R-3 | $O(EN)$ emitter blow-up | ~~Medium~~ **Low** | **Over-weighted.** Measured: 8 emitters cost 1.36× base, not 9× — per-body work swamps the field sum. 13.6 µs against a 1000 µs budget, and the cap holds (16 supplied ≡ 8) |
| R-4 | Arcade vs. real magnetism | Medium | Open — **widened** by the non-physical falloff exponent (PARAM-6) |
| R-9 | Fine-particulate look foreclosed | Low | **Closed 2026-08-28 on measurement.** Fails on both axes: 0.20 m and 0.12 m bodies blow the frame budget (6.18 / 5.83 ms vs 5 ms), and 0.12 m breaches the overlap tripwire at 67%. The original conclusion was right even though the original reasoning (PARAM-11) was wrong |
| R-10 | Fixed constraints do not scale — 40 bodies gave one island at 12.55 ms p95 vs a 5 ms budget | ~~High~~ | **Closed** — compound shapes implemented; p95 **1.64 ms**, ~3× headroom, variance collapsed (I-24) |
| R-5 | Gate measures the cheap half | ~~High~~ Medium | Downgraded — D-4a applied, residual is clump-size bound |
| R-6 | Injection interface contradiction | ~~High~~ — | **Closed** — D-1 |
| R-7 | No numeric defaults | ~~High~~ — | **Closed** — D-2 |
| R-8 | Truncated source equations | ~~Low~~ — | **Closed** — D-5, having caught a real sign error |

**R-1 is the project's only critical open risk.** DR-0001 did not touch it;
[implementation-plan.md](implementation-plan.md) schedules it — split into a cheap
headless half (0b.2) and the real on-device half (0c.3) — and gives it an approved
structural fallback.

**R-4 got slightly worse, deliberately.** The falloff exponent is a conscious, named
departure from physics adopted because the physical model does not play. Surface it in
the debug overlay (PARAM-8) and expect to explain it.
