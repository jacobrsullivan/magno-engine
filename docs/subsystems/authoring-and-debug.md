# Subsystem — Authoring and Debug

**Parent:** [../architecture.md](../architecture.md) Layer 1 (host-side).
**Satisfies:** PR-11, PR-12.
**Owns:** the designer parameter surface and the on-device debug overlay.

## 1. Principle

Designers tune feel, not physics. **SI units are a debug view, not the authoring
default.** A designer should be able to retune the core end-to-end without touching
C++ or reading a single tesla value *(PR-11)*.

## 2. Parameter surface

**AUTH-1** *(P1)* — Designers author, as game numbers: field **strength**, **falloff**
exponent $p$, **latch** threshold, **break** force, **saturation**, and **radius**.
Starting values and derivation rules: [parameters.md](parameters.md).

**AUTH-2** *(P1)* — Attract, repel, and align gains are **independently** tunable
*(PR-4)*. Zeroing one must not disturb the others.

**AUTH-3** *(P1)* — Parameters live in a data asset, not in code. Changing feel does
not require a GDExtension rebuild.

**AUTH-4** *(P2)* — An SI debug view converts game numbers to physical units for
cross-checking against the offline twin ([offline-twin.md](offline-twin.md)).

## 3. Debug overlay

**AUTH-5** *(P1)* — The overlay draws, simultaneously:


1. Field axis $\hat{\mathbf{m}}$ and polarity
2. Field radius, and the $R_{\mathrm{near}}$ / $R_{\mathrm{latch}}$ bands
3. Per-body force and torque vectors
4. Latch state per body (Free / Captured / Contacting / Latched / Released)
5. Emitter budget — active count against $E_{\max}$, and which modules were culled
6. **Clamp activation rate** — sustained activation above a few percent in normal play
   is a tuning bug, not a safety net doing its job (PARAM-5)
7. **Falloff exponent $p$** — the most load-bearing non-physical number in the system
   (PARAM-8)

**AUTH-6** *(P1)* — The overlay runs **on device**, not only in the editor. Problems
that matter are thermal and device-specific.

**AUTH-7** *(P1)* — Overlay cost is under 1 ms and it is excluded from the
MagnetoForce budget in [../performance.md](../performance.md). It must be togglable
and off by default in release builds.

**AUTH-8** *(P0)* — A frame-time HUD exists from Phase 0. The Phase 0 gate cannot be
judged without one.

## 4. Boundary

Field **visualisation** (the pretty field lines) is a GPU/VFX pass, distinct from this
overlay, and is never part of the force solve
([field-solver.md](field-solver.md) FS-11). Both read simulation state; neither writes it.

## 5. Acceptance

- All five overlay elements visible at once on device, under 1 ms.
- A designer performs a full retune with no engineer involvement and no rebuild.
