# MagnetoCore — Governing Documents

These artifacts govern the project. The proposal is the "why"; everything else is the
contract. **Where the proposal and a governing artifact disagree, the artifact wins**
and the disagreement is a bug to file.

## Reading order

| # | Document | Answers |
|---|---|---|
| 1 | [requirements.md](requirements.md) | What must be true to ship. PR-1..PR-14, assumptions, non-requirements, traceability. |
| 2 | [architecture.md](architecture.md) | How it is put together. Three layers, tick order, data model, API, invariants. |
| 3 | [subsystems/](subsystems/) | Detailed specs, one per subsystem. |
| 4 | [performance.md](performance.md) | The budget, the measurement protocol, and the Phase 0 gate. |
| 5 | [device-runbook.md](device-runbook.md) | The iOS build/export pipeline, its silent packaging traps, and the checklist for PERF-7. Measured on an A16 release build 2026-10-31; a floor-class device is still outstanding. |
| 6 | [implementation-plan.md](implementation-plan.md) | Build order, step size, and what each step proves. |
| 6 | [risks.md](risks.md) | How this fails, and what is being done about it. |
| — | [magnetocore-proposal.md](magnetocore-proposal.md) | Source of record. Original rationale and framing. |
| — | `activity_log.md` | What was actually built, what broke, and how it was fixed. **Kept local, not published** — the `I-` numbers cited throughout these documents point at it as provenance, and anything load-bearing is summarised where it is used. |

## Subsystems

| Spec | Owns | Satisfies |
|---|---|---|
| [field-solver.md](subsystems/field-solver.md) | Field evaluation, near-field LOD, softening, emitter budget | PR-4, PR-5, PR-9, PR-13 |
| [parameters.md](subsystems/parameters.md) | Starting values and the derivation rule behind each | PR-11 |
| [materials.md](subsystems/materials.md) | Five material classes, force/torque models | PR-3, PR-10 |
| [attachment.md](subsystems/attachment.md) | Latch/break state machine, mass and inertia rebuild | PR-6, PR-7 |
| [authoring-and-debug.md](subsystems/authoring-and-debug.md) | Designer parameters, debug overlay | PR-11, PR-12 |
| [offline-twin.md](subsystems/offline-twin.md) | Constant fitting, LUT bakes, clamp regression | PR-14 |

## Requirement ID scheme

- `PR-*` — product requirements, in [requirements.md](requirements.md). Numbering
  carried from the proposal so external references keep working.
- `A-*` — assumptions. Reversible; re-read before coding if one flips.
- `FS-*`, `MAT-*`, `ATT-*`, `AUTH-*`, `TWIN-*`, `PERF-*`, `PARAM-*` — subsystem
  requirements. Each traces back to a `PR-*`.
- `D-*` — decisions, in [decisions/](decisions/).
- `R-*` — risks, in [risks.md](risks.md).
- `*-Q*` — open questions, owned by whichever document raises them.

## Decision records

| Record | Status |
|---|---|
| [decisions/0001-phase-0-blockers.md](decisions/0001-phase-0-blockers.md) | **APPROVED 2026-08-22.** Resolved R-6, R-7, R-8, Q-1; downgraded R-5 |

Decision records are history, not spec. The governing artifacts above are authoritative.

## Status (2026-10-31)

**Phases 0–3 are implemented and pass on desktop and on an iPhone 15 (A16) release
build.** At the 64-body design point the whole budget is 2.92 ms of 6 ms, and a 20-minute
soak showed no thermal degradation ([performance.md](performance.md) §2b). R-1 held on
hardware: zero NaNs, zero settled penetration, zero velocity spikes.

What is still open, none of it code:

1. **PERF-7 is not formally satisfied.** The A16 sits above the pinned floor, so the gate
   still needs an A15-class iPhone or a Snapdragon 7-series Android
   ([performance.md](performance.md) §2a).
2. **Playtest of clump handling** (R-2) and the **rendered debug overlay** (PR-12) need a
   human and a screen, not a headless run.

The three Phase 0 blockers were resolved by [DR-0001](decisions/0001-phase-0-blockers.md);
every derived parameter now has a value and a rule ([subsystems/parameters.md](subsystems/parameters.md)).
