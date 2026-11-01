# game/ — Godot 4.x host

Layer 1 of the runtime ([../docs/architecture.md](../docs/architecture.md)). Scene
graph, input, render, and the two Phase 0a probe scenes.

**Physics backend must be Jolt.** `project.godot` requests it; verify in Project
Settings on first open (`physics/3d/physics_engine`).

## Phase 0a scenes — RUN on desktop 2026-08-23

Both have executed headlessly on the dev Mac under **Godot 4.7.2 / Jolt**, and both ran
on an iPhone 15 (A16) release build on 2026-10-31 as part of `device_suite.tscn`
([../docs/performance.md](../docs/performance.md) §2b). The A16 is above the pinned
floor, so per PERF-1 **none of these desktop numbers is a gate result**.

| Scene | Step | Result |
|---|---|---|
| `probe_contact_authority.tscn` | **0a.2** (spike) | No slop breach to **10 MN** (0.17 mm peak penetration). Tunnels a 2 cm collider at **100 N without CCD**, no tunnel to 10 MN with it |
| `static_clump.tscn` | **0a.3** | Physics step p50 **0.776 ms** / p95 **1.166 ms**, 41/41 bodies awake. Desktop only — **exit criterion 2 is not satisfied** |

```bash
godot --headless --path game                              # runs 0a.2
godot --headless --path game scenes/static_clump.tscn     # runs 0a.3
```

### What 0a.2 changed

`F_max` stays at 72 N but is no longer derived from contact slop — measured solver
authority is ~138,000× the clamp, so that premise was false. It is now grounded in the
peak-acceleration target (PARAM-3). **CCD became a mandatory body-setup requirement**
(PARAM-3a, FS-4b): it, not the clamp, is doing most of the work against R-1.

### Two traps these scenes were built to avoid

- **A sleeping scene measures nothing.** The first 0a.3 run reported a comfortable
  0.638 ms p95 with every body asleep — a false pass. Fixtures set `can_sleep = false`
  (PERF-13).
- **`PHYSICS_3D_ACTIVE_OBJECTS` reads 0 under Jolt in Godot 4.7** even while the solver
  is working. Count `RigidBody3D.sleeping` directly; when a monitor contradicts a
  measurement, trust the measurement (PERF-14).

## Still required for PERF-7

1. A device at or below the pinned floor
   ([../docs/performance.md](../docs/performance.md) §2a) — an A15-class iPhone or a
   Snapdragon 7-series Android. The A16 run is a strong negative test and a weak positive
   one.
2. Run `scenes/device_suite.tscn` there, then `scenes/thermal_soak.tscn` from cold
   ([../docs/device-runbook.md](../docs/device-runbook.md)). `static_clump` self-soaks
   20 s before sampling (PERF-3) and reports p95 (PERF-4).
3. Record the numbers in `performance.md` §2b.

Nothing in `magnetoforce/` depends on these scenes; the field core is fully tested
headlessly.
