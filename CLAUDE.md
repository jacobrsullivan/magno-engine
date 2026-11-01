# magno-engine — working notes for Claude

Physics runtime for **MagnetoCore**. See [README.md](README.md) for the pitch.

**The governing documents are in [docs/](docs/README.md), and they win over the
proposal.** Before changing behaviour, read the artifact that owns it:

| Question | Document |
|---|---|
| Is this required? What priority? | [docs/requirements.md](docs/requirements.md) (PR-1..PR-14) |
| Where does this belong? | [docs/architecture.md](docs/architecture.md) |
| How should this subsystem behave? | [docs/subsystems/](docs/subsystems/) |
| Can I afford this? | [docs/performance.md](docs/performance.md) |
| What number do I use? | [docs/subsystems/parameters.md](docs/subsystems/parameters.md) |
| What should I build next? | [docs/implementation-plan.md](docs/implementation-plan.md) |
| What happened already? | `activity_log.md` — maintainer's local log, gitignored; append to it when it is present, and summarise anything load-bearing in the governing document |
| Is this a known failure mode? | [docs/risks.md](docs/risks.md) (R-1..R-8) |
| Why was this decided? | [docs/decisions/](docs/decisions/) — history, not spec |
| Why was it designed this way? | [docs/magnetocore-proposal.md](docs/magnetocore-proposal.md) |

Cite requirement IDs (`PR-5`, `FS-3`, `ATT-9`, `R-6`) in commits and comments. If a
change contradicts an artifact, update the artifact in the same change or say why not.

## What is and isn't being built here

- **Being built:** MagnetoForce — a C++ GDExtension that evaluates the field model and
  injects force/torque per physics tick.
- **Not being built:** a rigid-body engine, a Maxwell solver, eddy-current FEM,
  hysteresis, soft bodies, fluids, or lockstep netcode. If a task starts to look like
  one of those, stop and flag it.
- **Never ships on device:** Python, Magpylib, Chrono, MuJoCo, Genesis. Those are
  authoring/CI-side only, under `magnetoforce/tools/`.

## Layout

| Path | Contents |
|---|---|
| `magnetoforce/` | The engine. `make test` runs everything. See its README. |
| `game/` | Godot 4.x project — `scenes/`, `scripts/`, `addons/` (built extension lands in addons) |
| `magnetoforce/tools/` | Offline authoring tools, never shipped. `fit_params.cpp` solves the derived constants, `bench_emitters.cpp` profiles emitter cost, `bake_lut.py` + `compare_twin.py` are the Magpylib digital twin. Note it holds **both** C++ and Python; the clamp regression test lives in `magnetoforce/tests/`, not here |
| `docs/` | Governing documents — requirements, architecture, subsystems, performance, risks |
| `notes/roadmap.md` | Active focus — read this first, keep it current |

## Tick order (do not reorder without saying why)

1. Read player field parameters.
2. Broadphase: bodies in field radius — **reuse Jolt's overlap query, never write a second one**.
3. Per body: evaluate `B`, `∇B`, material model, softened force/torque.
4. Inject via `apply_force` / `apply_torque` inside `_integrate_forces`.
5. After contacts: promote Contacting → Latched; demote on break.
6. If the latched set changed, rebuild compound/constraints and the emitter list.
7. Solver integrates velocities, contacts, joints.

## Invariants

- **Never evaluate the dipole at `r = 0`.** Floor the radius, clamp force and torque to
  a multiple of the contact solver's restoring force. A NaN or a tunnelled body is a P0 bug.
- **Inside the latch radius, singular attraction stops** and the constraint/compound
  system owns the body. The two systems must never both be pulling.
- **Emitter count is hard-capped** (8 in v1). Overflow modules keep their collision mass
  but stop emitting — they do not silently degrade the budget.
- **Latch rebuilds mass and inertia.** A heavier, off-axis core is the design, not a bug.
- **Material classes are the design, not an approximation to apologise for.** Soft iron
  does not reverse under reversed polarity. Do not "fix" that.
- **Designers author game numbers**, not SI units. SI is a debug view.

## Performance is a gate

MagnetoForce ≤ 1 ms, solver ≤ 5 ms, of a 16.7 ms frame, with ≥ 64 active bodies on a
pinned mid-range device. The 6 ms total is the constraint; the split is bookkeeping. The force solve is a tight SIMD loop over the overlap list in C++ —
never a GDScript scene-graph walk. Field visualisation is a GPU debug/VFX pass and is
not part of the force solve. If a change costs frame time, measure on device before
defending it.

## Conventions

- Physics and force code is C++ in `magnetoforce/`. GDScript is for scene wiring,
  input, and debug UI only.
- Anything Python is offline tooling under `magnetoforce/tools/` and must never become a runtime
  dependency.
- Update `notes/roadmap.md` when the active focus moves.
- Equations in the docs are LaTeX (`$...$` inline, `$$...$$` display). Five were
  reconstructed from truncated source images and are marked *(R)* — do not treat those
  as settled ([docs/risks.md](docs/risks.md) R-8).

## Things that will trip you up

1. **Falloff is deliberately non-physical.** Force uses a tunable exponent $p$
   (default 2.0) in the far and mid bands, not the physical $r^{-4}$ — which leaves the
   outer 80% of the field imperceptible. Physical falloff is retained inside
   $R_{\mathrm{near}}$. Do not "fix" this (PARAM-6, PARAM-7).
2. **Two-pole is the primary field model**, not a near-contact special case. The point
   dipole applies to a thin outer shell and may be deleted outright (FS-6, FS-7a).
3. **Evaluation and application are separate.** `MagnetoStep()` is a pure function over
   a contiguous SoA mirror; force application is a flat loop afterwards. Do not move
   evaluation into `_integrate_forces` — that path exists only as a debug reference
   ([docs/architecture.md](docs/architecture.md) §4).
4. **Conductive drag has no leading minus** in its cross-product form. If a copper ring
   speeds up in the field, that is the bug (MAT-4b).
5. **Parameters have derivation rules.** Changing a value is a retune; changing a
   *rule* is a decision and gets recorded in `docs/decisions/` (PARAM-9).

**R-1 — the dipole singularity at contact — is the only critical open risk.** It is
still the most likely way the vertical slice fails. Treat any NaN, tunnel, or velocity
spike as P0.
