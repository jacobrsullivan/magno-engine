# MagnetoCore — Performance Budget and Gate

**Satisfies:** PR-8.
**Governs:** the numbers the project is allowed to spend, and how they are measured.

## 1. Budget

| Budget | Target |
|---|---|
| Display | 60 FPS (16.7 ms) |
| Physics step | 60 Hz fixed, 1 MagnetoForce iteration per step |
| **MagnetoForce** | **≤ 1 ms** |
| **Rigid-body solver** | **≤ 5 ms** |
| Dynamic bodies | ≥ 64 active, 200 present |
| Field emitters | 8 hard cap in v1 |
| Target device | See §2a — pinned units, not a class |

Physics + MagnetoForce together stay inside **6 ms of a 16.7 ms frame**, leaving
~10 ms for render, game logic, and OS overhead on a mid-range mobile SoC. That
remainder is tight, and it is the reason the 6 ms is a ceiling rather than a goal.

**The 6 ms total is the real constraint; the internal split is bookkeeping.** The split
was re-weighted from the proposal's 2 ms / 4 ms to 1 ms / 5 ms
([decisions/0001-phase-0-blockers.md](decisions/0001-phase-0-blockers.md) D-4b): the
field solve is ~512 closed-form evaluations at the v1 cap and nowhere near 2 ms, while
the solver carries the growing-clump cost that nothing previously budgeted. Slack moved
to where the risk is. If 1 ms proves genuinely tight once emitters and materials land,
move the boundary back and record it.

## 2. Measurement protocol

A number that was not measured this way does not count.

**PERF-1** — Measure **on device**, never in the editor.

**PERF-2** — Measure in a **release build** with optimisation on.

**PERF-3** — Measure at **sustained thermal load**, after the device has been running
the scene long enough to throttle. Cold-start numbers are marketing, not engineering.

**PERF-4** — Report the **95th-percentile** frame time, not the mean. A 60 FPS average
with periodic 40 ms spikes is a failure.

**PERF-5** — MagnetoForce and solver times are measured separately, so a regression
can be attributed.

**PERF-6** — The debug overlay is excluded from the budget and off in release
([subsystems/authoring-and-debug.md](subsystems/authoring-and-debug.md) AUTH-7).

## 2a. Target devices

**Specified by a spec floor, then pinned to physical units.** A model name alone ages
badly; a floor with named exemplars does not.
([decisions/0001-phase-0-blockers.md](decisions/0001-phase-0-blockers.md) D-3.)

**Floor:** a device whose *sustained* (post-throttle) CPU and GPU throughput sits at or
below the 30th percentile of the active install base at launch, running the oldest OS
version the project supports.

| Slot | Pinned unit | Status |
|---|---|---|
| iOS floor | **iPhone SE (3rd gen, A15)** | **Not owned.** The proposal names "current iPhone SE class" — conservative, because the devices that replaced the SE line are faster |
| Android floor | **A current-generation Snapdragon 7-series mid-ranger** | **Not owned.** Pick by what is purchasable, then write the exact model here |

### Hardware actually available (surveyed 2026-10-25, OS versions re-read 2026-10-31)

Two iPhones are USB-attached to `bobs-mac-mini` and reachable over Tailscale:

| Device | Model | SoC | iOS | Verdict |
|---|---|---|---|---|
| `4a81a521…` | iPhone10,5 — **iPhone 8 Plus** | A11, 3 GB | **16.7.16** | 🚨 **Unreachable from this toolchain.** Developer Mode is on and `libimobiledevice` pairs with it, but Xcode 27.2 reports CoreDevice `Pairing State: unsupported`, so it is not an eligible run destination at all |
| `00008120-…` | iPhone15,4 — **iPhone 15** | A16, 6 GB | **26.7.2** (`23H128`) | Usable, **measured 2026-10-31** — but **well above the floor**, faster than the A15 SE this table pins |

**Neither device is the floor, and that asymmetry decides what a run means:**

- **A failure on the iPhone 15 is decisive.** If an A16 cannot hold the budget, no mid-range
  Android will, and the result stands on its own.
- **A pass on the iPhone 15 proves very little** about a Snapdragon 7-series. It is the
  optimistic end of the range, more so than the SE would have been.

So the iPhone 15 run is a **strong negative test and a weak positive one**. Worth doing —
it is the first real mobile data and it costs nothing — but a pass must not be recorded
as PERF-7 satisfied.

> **The Android slot is still an action, not a name**, and the iPhones do not remove it. Buy one this week and record the exact
> model here. Current-quarter availability and part numbers could not be verified when
> this was written, so treat the description as a spec, not a recommendation.

**PERF-9** — Both units live on a desk, not in a lab queue. A gate you have to book is
a gate you skip.

**PERF-10** — If the team already owns something slower than the floor, use that
instead. The oldest device on hand beats the ideal device you have to order.

**PERF-11** — Measurement follows PERF-1..PERF-5, including a **20-minute thermal soak**
before any number is recorded. The editor and the dev Mac are never valid gate
measurements.

## 2b. Measurements to date

Desktop, headless, Apple silicon — **directional only, none of these are gate results**
(PERF-1). Full record: [../activity_log.md](../activity_log.md).

| Measurement | Value | Reading |
|---|---|---|
| Solver authority, steady force (0a.2) | no slop breach to **10 MN**, 0.17 mm peak penetration | ~138,000× the 72 N clamp; penetration is not the binding constraint |
| Tunnelling, CCD **off** (0a.2) | tunnels a 2 cm collider at **100 N** | CCD is load-bearing (PARAM-3a) |
| Tunnelling, CCD **on** (0a.2) | no tunnel to **10 MN** | — |
| Static clump physics step (0a.3) | p50 **0.776 ms**, p95 **1.166 ms**, 41/41 bodies awake | ~4.3× headroom vs the 5 ms budget **on desktop** |

**Read the clump number as a warning, not a pass.** A mid-range mobile SoC is plausibly
3–8× slower than this machine for single-threaded solver work, which would put p95 at
3.5–9.3 ms against a 5 ms budget. Exit criterion 2 is genuinely at risk on target
hardware and must be re-run there.

> **That 3–8× estimate has now been measured, and it was far too pessimistic.** On the
> A16 the physics step came in **1.15–1.45×** desktop and MagnetoForce **2.1–2.6×**, not
> 3–8×. The estimate is kept above as written because it drove real decisions; it is
> wrong for this SoC class and must not be reused as a planning figure. It says nothing
> about the Snapdragon 7-series floor, which remains unmeasured.

### On device — iPhone 15 (A16), iOS 26.7.2, 2026-10-31

All ten suite entries ran in one launch, 420.8 s, zero truncations. **None of these are
gate results either** — see the three protocol failures below the table.

| Scene | physics step p50 / p95 | MagnetoForce p50 / p95 | Verdict |
|---|---|---|---|
| 0a.3 static clump (41 bodies, 32-shape compound) | **0.836 / 0.893 ms** | — | within 5 ms |
| 0d vertical slice (40 cubes) | **1.34 / 2.10 ms** | **66 / 94 µs** | PR-5 PASS |
| 0c.3 PR-5 soak (48 bodies, max field) | — | — | 0 NaN, 0 settled penetration, 0 spikes |
| PERF-8 n=8 | 0.65 / 1.10 ms | 19 / 23 µs | within budget |
| PERF-8 n=16 | 0.80 / 1.33 ms | 30 / 36 µs | within budget |
| PERF-8 n=32 | 1.17 / 1.67 ms | 55 / 80 µs | within budget |
| **PERF-8 n=64** | **1.81 / 2.73 ms** | **102 / 134 µs** | within budget |

**At the 64-body design point the whole budget is 2.86 ms of the 6 ms allowed** —
MagnetoForce at 13% of its 1 ms and the solver at 55% of its 5 ms. The sweep is close to
linear in body count (≈ 2.1 µs/body at n=64), so the O(E·N) emitter cost is behaving as
FS-13 assumes. P1, P2 and P3 verbs all passed on device.

**Three reasons this is not PERF-7 satisfied, any one of which is sufficient:**

1. **PERF-2 — it is a debug build.** The only extension archive that exists is
   `libmagnetoforce.ios.template_debug.arm64.a`, linked against a `template_debug`
   engine. No release iOS export has ever been produced. Debug is the *pessimistic*
   direction, so the headroom above is real, but the protocol says release and this
   is not release.
2. **PERF-3 / PERF-11 — the soak is 20 seconds, not 20 minutes.** The suite's own
   420 s runtime applies some sustained load, but no entry measures post-throttle.
3. **The device is above the floor.** §2a already pre-committed to this: a pass on the
   iPhone 15 "must not be recorded as PERF-7 satisfied". The A11 that would have
   bracketed it from below is unreachable (`Pairing State: unsupported`), so the floor
   is **unbracketed from below** and the Android slot is still unfilled.

**A fourth caveat that is not a protocol failure but was luck.** Every scene after the
first logged `parameter sheet failed to load: cannot open
'../magnetoforce/params/default.params'` — that `res://..` path escapes the project root
and cannot exist inside an exported `.pck`. `MagnetoField::_ready` prints the error and
*continues*, directly contradicting its own comment ("a bad sheet is a hard failure, not
a silent fallback"). The run is still numerically valid: all 22 keys in the sheet were
compared field-by-field against the compiled `Params` struct defaults and are identical,
so the fallback produced the same numbers the sheet would have. That equality is a
coincidence of maintenance, not a guarantee — fix both the path and the contract before
the next device run (activity_log I-65).


### On device, RELEASE build — iPhone 15 (A16), iOS 26.7.2, 2026-10-31

**This is the PERF-2-compliant run.** `template_release` engine and extension, verified
byte-for-byte before launch (activity_log I-67, I-70, I-71). Ten entries in one launch,
420.7 s, **0 not recorded**, parameter sheet loaded by all 9 field-bearing scenes.

| Scene | physics p50 / p95 | MagnetoForce p50 / p95 | max | over 5 ms |
|---|---|---|---|---|
| 0a.3 static clump (41 bodies) | 0.778 / **0.846** ms | — | 0.934 ms | **0 / 600** |
| 0d slice (40 cubes) | 1.43 / **2.22** ms | 69 / **88** µs | 17.88 ms | 60 / 3600 |
| PERF-8 n=8 | 0.72 / 1.16 ms | 23 / 30 µs | 5.09 ms | 60 / 3600 |
| PERF-8 n=16 | 0.89 / 1.41 ms | 32 / 43 µs | 4.32 ms | **0 / 3600** |
| PERF-8 n=32 | 1.27 / 1.86 ms | 54 / 69 µs | 5.62 ms | 60 / 3600 |
| **PERF-8 n=64** | 1.97 / **2.79** ms | 103 / **129** µs | 7.36 ms | 60 / 3600 |

**At the 64-body design point: 2.92 ms of the 6 ms budget** — solver 56% of its 5 ms,
MagnetoForce 13% of its 1 ms. PR-5 clean in every scene (0 NaN, 0 settled penetration,
0 velocity spikes); P1, P2, P3 all PASS; `0c.3` 48/48 latched, 96.0 kg, 7 penetration
events all arrival-transient, worst overlap 34% against the 33% 5c bound.

**Release made no material difference to the numbers.** Against the debug run: 0a.3 p95
0.846 vs 0.893 ms, 0d p95 2.22 vs 2.10 ms, n=64 p95 2.79 vs 2.73 ms and MagnetoForce 129
vs 134 µs — all inside run-to-run spread. Worth knowing for two reasons: the earlier
debug figures were already trustworthy, and **a future over-budget result cannot be
explained away as "it is only a debug build"**.

🚨 **The `max` and `over 5 ms` columns are contaminated by our own logging — do not
read them as physics.** `gate_0d` prints its AUTH-8 HUD line from *inside*
`_physics_process`, 6 times per run, and on device `print()` is a write to the log file
in `user://logs/` — flash I/O inside the measured tick. `static_clump` has **no** in-tick
print and reported **0 of 600** with a 0.934 ms max in the same launch; every `gate_0d`
instance has 6 and reported **exactly 60** breaching samples (= 6 prints × the ~10-sample
smoothing window of `TIME_PHYSICS_PROCESS`). That is instrumentation, and **PERF-6
already excludes it from the budget** — the HUD is meant to be an on-screen overlay on
device, not a log write.

**p95 is unaffected and remains the gate metric.** 60 of 3600 is 1.7%, so those samples
sit *above* the 95th percentile by construction and cannot move p95. Still unconfirmed
rather than proven: the clean test is to change the HUD cadence to every 300 steps and
check the count becomes 120 (activity_log I-72).

### PERF-11 thermal soak — iPhone 15 (A16), release, 2026-10-31

64 bodies, 1200 s of continuous load, 20 x 60 s buckets. **19 of 20 buckets recovered**
— the log truncated mid-report (activity_log I-76), so the formal post-soak bucket and
RESULT line are missing. Everything below is from the surviving buckets.

| | bucket 1 (cold) | buckets 2–19 range | bucket 19 (19 min) |
|---|---|---|---|
| physics p50 | 2.05 ms | 2.03 – 2.10 ms | 2.09 ms |
| physics **p95** | 2.74 ms | **2.12 – 2.36 ms** | **2.27 ms** |
| physics max | 3.09 ms | 2.29 – 4.82 ms | 3.94 ms |
| over 5 ms | **0 / 3600** | **0 / 3600, every bucket** | **0 / 3600** |
| MagnetoForce p95 | 229 µs | 214 – 225 µs | 224 µs |

**There is no measurable thermal degradation.** p50 holds between 2.03 and 2.10 ms for
nineteen consecutive minutes and p95 between 2.12 and 2.36 ms after the first bucket,
which carries startup. The A16 does not throttle under this load at this body count —
the opposite of what the soak was built to catch, and the reason the gate's remaining
risk is the floor device, not the duration.

**Status against PERF-11: substantially met, not formally.** The device sustained the
full 20 minutes and the curve is flat, but the recorded numbers span 0–19 min rather
than the 19–20 min window the protocol names. A clean artifact needs one more 21-minute
run on the hardened build, which now writes `user://logs/soak_report.txt` by explicit
`flush()` instead of trusting the engine's log buffer.

🚨 **MagnetoForce timing has ~2x run-to-run variance on device that is neither
thermal nor code** (activity_log I-78): 100 µs in the suite run against 195–232 µs here,
same 64 bodies and same engine. Ruled out as thermal (flat from t=10 s cold to
t=1190 s hot) and as structural (the same wrapper on desktop shows no difference). The
variance falls on single-threaded MagnetoForce while multi-threaded Jolt moved ~5%,
which points at clock or core-class scheduling. Both values sit at 10–23% of the 1000 µs
budget so no verdict moves — **but a MagnetoForce result near the budget cannot be
trusted from a single run.**

### Reading an `OVER BUDGET` verdict

`0a.3` and `0d` also report **max** and **how many samples breached**. PERF-4 fixes the
metric at p95 and treats spikes as failures, so these are context, never a filter —
outlier rejection would hide exactly what the gate looks for. They exist because p95
alone cannot separate interference from real pressure: a desktop `0a.3` run reported p95
**8.317 ms** with p50 flat at 0.597 ms and was recorded as a completed, over-budget
result; the same scene run alone gave **0.758 ms**. It was a stall on a machine that was
building at the time (activity_log I-68). **A few breaching samples with a large max is
interference; many is a breach.** And do not measure on a machine that is simultaneously
building — the desktop suite is directional only, but a corrupted directional number
still costs a day.

## 3. The Phase 0 gate

**Phase 0 is a gate, not a milestone.**

> **Exit criterion 1: 40 ferro cubes slam into the core at 60 FPS on the pinned device
> without explosions.**
>
> **Exit criterion 2: a hand-authored 32-body static compound, plus 40 free cubes,
> holds 60 FPS.**

If either fails, the response is to **reduce** — body count, field radius, or solver
islands — **not to add fidelity**. Adding Maxwell accuracy to a build that cannot hold
frame is the failure mode this gate exists to prevent.

**Criterion 2 needs no new systems.** Measuring compound-assembly solver cost does not
require the latch system — author the compound by hand in the scene and measure it.
This closes the gap where Phase 0 could pass while never testing the expensive case
([decisions/0001-phase-0-blockers.md](decisions/0001-phase-0-blockers.md) D-4a).

**PERF-7** — No Phase 1 work starts until both criteria pass on a pinned device.

**PERF-12** — The 32-body compound scene is kept permanently as a performance
regression fixture, not deleted after the gate.

**PERF-13** — Performance fixtures set `can_sleep = false` on every body. A settled
scene sleeps and measures nothing — the first 0a.3 run reported a comfortable 0.638 ms
p95 with every body asleep, which would have been a false pass
([../activity_log.md](../activity_log.md) I-11).

**PERF-14** — Measure `TIME_PHYSICS_PROCESS`, not frame delta; the budget in §1 is a
solver budget. Do not trust `PHYSICS_3D_ACTIVE_OBJECTS` — it reads 0 under Jolt in
Godot 4.7 while the solver is demonstrably working. Count `RigidBody3D.sleeping`
directly, and when a monitor contradicts a measurement, trust the measurement.

## 4. Cost model

Field evaluation is $O(EN)$ — emitters × bodies in radius. At the v1 cap that is
8 × 64 ≈ 512 evaluations per tick.

**512 closed-form dipole evaluations is not 2 ms of work** — it is likely one to two
orders of magnitude cheaper. That is why the budget was re-split to 1 ms / 5 ms (D-4b).
The real frame-time risk sits in the solver line, specifically contacts and constraints
on a **growing latched assembly**, which the original budget table did not model at all
and which Phase 0 exit criterion 2 now exercises.

**PERF-8** — The performance suite measures solver cost as a function of
latched-assembly size, not just free-body count. Phase 0 exit criterion 2 is its first
data point; extend to a sweep (8 / 16 / 32 / 64-body compounds) during Phase 1.

## 5. Implementation constraints that follow from the budget

- MagnetoForce is a tight SIMD loop over the overlap list in C++, not a GDScript
  scene-graph walk ([subsystems/field-solver.md](subsystems/field-solver.md) FS-12).
- No allocation in the hot loop.
- One broadphase — Jolt's (FS-9).
- Sleeping bodies outside the radius are skipped (FS-10).
- Inert bodies early-out at zero cost
  ([subsystems/materials.md](subsystems/materials.md) MAT-8).
- Field visualisation is a GPU pass, outside the solve (FS-11).

## 6. Open items

- ~~**PERF-Q1.** Name the two target devices.~~ **Closed** by §2a (D-3) — iOS pinned;
  the Android slot is now a purchase action with a recorded spec, not an open question.
- ~~**PERF-Q2.** The 2 ms / 4 ms split is probably mis-weighted.~~ **Closed** by D-4b —
  re-split to 1 ms / 5 ms. Still re-derive after the first on-device measurement rather
  than defending it.
- **PERF-Q3.** No budget line exists for the field VFX pass, which on a mid-range GPU
  may cost more than the entire physics solve.
