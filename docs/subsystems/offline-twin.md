# Subsystem — Offline Digital Twin

**Parent:** [../architecture.md](../architecture.md), offline tier. Lives in
`magnetoforce/tools/`.
**Satisfies:** PR-14, and supplies the constants every other subsystem is missing.
**Owns:** constant fitting, LUT bakes, clamp regression tests.

## 1. Principle

Dedicated field solvers stay in the toolchain, **off the phone**. Magpylib computes
what the arcade model should approximate; it never runs at 60 Hz on a handset.

**TWIN-1** *(P0)* — Python, Magpylib, Chrono, MuJoCo, and Genesis must never become a
runtime dependency of the mobile binary. This is a hard architectural boundary
([../architecture.md](../architecture.md) invariant 6), not a preference.

## 2. Responsibilities

**TWIN-2a** *(P1)* — **Directional honesty checked 2026-08-28.** `magnetoforce/tools/compare_twin.py`
compares the shipped two-pole model against a Magpylib cylinder on axis over 1–4 m:
falloff $r^{-3.31}$ against $r^{-3.06}$, **agreeing to 0.25**, with 35.5% max shape
deviation once magnitudes are normalised. Magnitudes are *expected* to differ — the
arcade model is deliberately rescaled (PARAM-6) — so the exponent is the meaningful
comparison. The tool exits non-zero if they ever drift apart by more than 0.5.

**TWIN-2** *(P1, Phase 0–1)* — **Fit arcade constants.** Susceptibility $\chi$,
saturation $m_{\mathrm{sat}}$, conductivity scale $\sigma$. Starting values and their
derivation rules now live in [parameters.md](parameters.md), so this is refinement
rather than a blank-sheet exercise — see §5.

**TWIN-3** *(P2)* — **Done 2026-08-28.** `magnetoforce/tools/bake_lut.py` bakes a hero magnet's near
field with **Magpylib 5.2.3** — a genuine field-solver bake, not a stand-in.

The hero piece is a **cylinder**: non-spherical, and axisymmetric, so the LUT is 2D in
$(r, z)$ rather than 3D. That is the difference between **64 KB and ~8 MB**, and it is
what makes TWIN-7 satisfiable at all. Sampling outside the baked domain returns false so
the caller falls back to the analytic model; silent extrapolation would be a
plausible-looking lie.

**TWIN-4** *(P0)* — **Regression-test the clamps.** Verify that clamped dipole forces
stay below the contact clamp across the full parameter range. This is the automated
counterpart to the PR-5 soak test and the main defence against
[../risks.md](../risks.md) R-1.

## 3. LUT contract

**TWIN-5** *(P2)* — A baked LUT carries a **checksum**. Runtime and bake must agree.

**TWIN-6** *(P2)* — **Implemented, and tested more heavily than anything else here —
the refusal path is the point.** On checksum mismatch the runtime refuses and names the
cause. Verified: a tampered payload byte is refused with "checksum" in the message;
truncation, wrong magic, a future version and a missing file are each refused distinctly;
and a refused LUT is **never partially loaded**. A silently stale LUT would look like a
tuning problem forever.

**TWIN-7** *(P2)* — LUTs are small enough to ship in a mobile binary; if a bake is not,
the hero object does not get one.

## 4. CI

**TWIN-8** *(P1)* — The clamp regression (TWIN-4) runs in CI, not by hand. It is
cheap, headless, and catches the class of bug that is most expensive to find on device.

**TWIN-9** *(P1)* — Because `MagnetoStep` is a pure function
([../architecture.md](../architecture.md) §6), the field solver can be exercised
headlessly off-device. CI should do so.

## 5. Sequencing — decided

The proposal schedules the whole twin in Phase 3. **Only TWIN-4 moves forward.**
([../decisions/0001-phase-0-blockers.md](../decisions/0001-phase-0-blockers.md) D-2,
approved.)

| Job | Phase | Why |
|---|---|---|
| **TWIN-4** clamp regression | **0** | The automated guard on R-1. Cheap, headless, and it protects the parameter sheet from a retune that violates FS-4 |
| TWIN-2 constant fitting | 1 | [parameters.md](parameters.md) supplies starting values and rules, so this became refinement rather than a blocker |
| TWIN-3 LUT bake | 3 | Unchanged — genuinely a fidelity job |

Pulling the entire twin forward was considered and rejected: it costs weeks, and what
Phase 0 actually needed was *starting numbers plus a guard*, which parameters.md and
TWIN-4 supply in days.

**TWIN-10** *(P0)* — TWIN-4 runs against [parameters.md](parameters.md) §3 in CI, so a
retune that violates the FS-4 clamp fails the build rather than shipping (PARAM-10).
