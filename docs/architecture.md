# MagnetoCore — System Architecture

**Status:** baseline, distilled from [magnetocore-proposal.md](magnetocore-proposal.md).
**Governs:** how the system is put together and where responsibility sits.
For *what* it must do, see [requirements.md](requirements.md).

## 1. Architectural thesis

No open-source engine ships Maxwell-accurate fields and game-grade rigid-body contacts
in one mobile binary. Field solvers compute fields but do not simulate contacts or a
16 ms frame. Mechanics engines simulate contacts but do not solve electromagnetism.

So: **do not build a rigid-body engine, and do not put a field solver on the phone.**
Take both off the shelf, and build only the thin layer that couples them.

**MagnetoForce is the product. The host and the rigid-body solver are commodities.**

## 2. Layers

```
┌─────────────────────────────────────────────────────────────┐
│  Layer 1 — Host: Godot 4.x                                  │
│  Mobile export (iOS/Android), scene graph, input, render,    │
│  VFX, debug UI                                               │
├─────────────────────────────────────────────────────────────┤
│  Layer 3 — MagnetoForce (C++ GDExtension)   ← the product    │
│  Field evaluation, material models, near-field LOD,          │
│  latch/break decisions, emitter budget                       │
├─────────────────────────────────────────────────────────────┤
│  Layer 2 — Rigid bodies: Jolt Physics                       │
│  Contacts, friction, restitution, CCD, constraints,          │
│  compound shapes, broadphase queries                         │
└─────────────────────────────────────────────────────────────┘

        offline, never on device
┌─────────────────────────────────────────────────────────────┐
│  Digital twin: Python + Magpylib  (magnetoforce/tools/)     │
│  Constant fitting, LUT bakes, clamp regression tests         │
└─────────────────────────────────────────────────────────────┘
```

Layer 3 is drawn between 1 and 2 deliberately: it is driven by the host's tick but
speaks to the solver, not to the scene graph.

### Layer 1 — Godot 4.x

Chosen for an open stack, first-class mobile export, and a swappable physics backend.
MagnetoForce is a **GDExtension** so the physics-loop code is native C++ without
requiring a custom engine build.

### Layer 2 — Jolt Physics

Standard for modern Godot 4.x. Optimized C++17, and it already provides everything the
project would otherwise have to write:

- Sphere, box, convex, compound, and mesh shapes
- Contacts, friction, restitution, continuous collision detection
- Fixed, hinge, slider, and 6DOF constraints, including breakable joints
- Fast spatial queries — **used for the field radius; MagnetoForce does not write a second broadphase**

### Layer 3 — MagnetoForce

A small C++ GDExtension. No Python. No FEM. Detailed in
[subsystems/field-solver.md](subsystems/field-solver.md),
[subsystems/materials.md](subsystems/materials.md), and
[subsystems/attachment.md](subsystems/attachment.md).

## 3. Tick order

Fixed 60 Hz physics step. One MagnetoForce iteration per step. Do not reorder without
recording why in this document.

1. **Read player field parameters** — strength, polarity, axis, on/off. *(PR-2)*
2. **Broadphase** — bodies within the field radius, via Jolt's existing overlap query.
3. **Evaluate per body** — $\mathbf{B}$, $\nabla B$, material model, softened
   $\mathbf{F}, \boldsymbol{\tau}$. *(PR-3, PR-4, PR-5)*
4. **Inject** into the rigid-body solver.
5. **After contacts** — promote Contacting → Latched; demote on break. *(PR-6, PR-7)*
6. **Rebuild** compound/constraints and the emitter list if the latched set changed.
7. **Solver integrates** velocities, contacts, joints.

Steps 3–4 are the hot loop. Steps 5–6 run only on state change.

## 4. The injection interface — decided

**Decision:** separate force *evaluation* from force *application*, and treat only the
evaluation as architecture.
([decisions/0001-phase-0-blockers.md](decisions/0001-phase-0-blockers.md) D-1, approved.)

The proposal specifies injection via `_integrate_forces`, Godot's per-body callback, and
*also* specifies "a tight SIMD loop over the overlap list in C++, not a GDScript
scene-graph walk". Those read as contradictory only because they describe two different
steps as if they were one:

| Step | Cost | Wants |
|---|---|---|
| **Evaluation** — $\mathbf{B}$, $\nabla B$, material model, softening | $O(E \cdot N)$, vectorizable | Contiguous data. This is the hot loop. |
| **Application** — write force/torque to bodies | $O(N)$ cheap writes | Nothing in particular. Costs about the same through any API. |

`_integrate_forces` is a poor **evaluation** home — it hands you one body at a time, so
there is nothing to vectorize — and a perfectly good **application** home.

### The design

1. MagnetoForce keeps a contiguous **struct-of-arrays mirror** of body state (pose,
   velocity, material parameters), refreshed each tick from the Jolt broadphase overlap
   result.
2. `MagnetoStep()` runs as a **pure function** over that mirror. No Godot types, no
   nodes, no RIDs inside it. This is the SIMD loop, and it stays headlessly testable
   (§6).
3. **Application** is a separate flat loop over the output arrays, writing through
   `PhysicsServer3D` body force/torque calls keyed by RID — server level, no per-node
   dispatch.
4. The `_integrate_forces` path is retained behind a debug flag as a reference
   implementation to A/B the fast path against.

> The exact `PhysicsServer3D` force/torque entry points and the RID lifecycle differ
> across Godot 4.x point releases. Verify the API surface against the pinned engine
> version before writing step 3; the design above does not depend on which specific
> call is used.

### Why this is safe to commit to now

**The pure-function boundary in step 2 makes the application path reversible.** If
server-direct writes turn out slower than node callbacks, swap step 3 for the debug
path and nothing else moves. This converts what looked like an expensive, irreversible
architectural fork into a Phase 0 measurement.

**Cost to watch:** refreshing the SoA mirror reads pose and velocity per body. Mitigate
by reading from the broadphase result, which already touches those bodies.

**Verify in Phase 0:** measure both paths at 64 bodies, keep the faster, record the
number in [performance.md](performance.md).

## 5. Data model

MagnetoForce owns four record types. All are plain data, contiguous, no inheritance.

**Core** — pose, radius, moment $\mathbf{m}$, mode (DC / pulse / AC), latch radius,
break force.

**Body** — pose, velocity, material class, susceptibility $\chi$, saturation
$m_{\mathrm{sat}}$, volume, latch flags.

**Emitter** — an extra dipole or two-pole source contributed by a latched module.
Budgeted; see [subsystems/field-solver.md](subsystems/field-solver.md) §5.

**Event** — latched, broken, saturated, budget-culled. Drained by the host each tick
for VFX, audio, and the debug overlay.

## 6. API surface

```
MagnetoStep(dt, core, bodies, emitters)
    -> { force[], torque[], latch[], break[], debug[] }
```

One entry point, arrays in, arrays out. The host maps the outputs onto force
application and joint create/destroy. Deliberate consequences:

- MagnetoForce holds **no** references to Godot nodes and does not touch the scene graph.
- The whole engine is testable headlessly, off-device, with no Godot instance.
- Determinism is achievable for debug and replay *(A-5)* because the step is a pure
  function of its inputs.

## 7. Boundaries

| Concern | Owner | Not the owner |
|---|---|---|
| Contacts, friction, CCD, constraints | Jolt | MagnetoForce |
| Spatial queries | Jolt broadphase | MagnetoForce (must not write a second one) |
| Field evaluation, material response | MagnetoForce | Jolt, GDScript |
| Latch/break *decision* | MagnetoForce | Host |
| Latch/break *execution* (joint create/destroy) | Host, via Jolt | MagnetoForce |
| Field visualisation | GPU / VFX pass | The force solve — visualisation never feeds back |
| Scene wiring, input, debug UI | GDScript | C++ |
| Constant fitting, LUT bakes | `magnetoforce/tools/` offline | Anything shipping |

## 8. Repository topology

```
game/            Godot 4.x project — scenes/, scripts/, addons/
                 The built GDExtension binary lands in addons/
magnetoforce/    C++ GDExtension source. The engine.
magnetoforce/tools/  Offline authoring tools. C++ and Python. Never a runtime
                     dependency.
docs/            These artifacts.
notes/           roadmap.md — active focus.
```

## 8a. Writing physics state: through the node, not around it

**When a Godot node owns a piece of physics state, write it through the node.** The
`PhysicsServer3D` API is for things the node does not model — force application,
broadphase queries, joint creation — **not** for state the node mirrors.

Violating this produced three separate bugs in Phase 0–1, each silent in a different way:

| What was written around the node | Symptom |
|---|---|
| `body_clear_shapes()` to disable an absorbed body | Node kept its stale shape index; Godot later removed a shape from an empty body (I-29) |
| Absorbed shape indices ignoring the core's own collider | Breaks removed the **wrong** shape; enough of them would delete the core's collider (I-30) |
| `body_set_param(BODY_PARAM_MASS)` for ATT-4 | Solver mass changed, `RigidBody3D.mass` stayed stale; gameplay code read the old value (I-32) |

None of the three showed up in a performance metric. Two of them looked like correct
behaviour right up until something read the other side of the divergence.

## 9. Architectural invariants

Violating one of these is a design regression, not a bug to be argued about.

1. **Never evaluate the dipole at $r = 0$.** Radius is floored; force and torque are
   clamped below contact-solver authority.
2. **The field and the constraint system never both pull the same body.** Inside the
   latch radius, singular attraction stops and the constraint owns the body.
3. **One broadphase.** Jolt's.
4. **Emitter count is hard-capped.** Overflow modules keep collision mass and stop
   emitting. The budget never silently degrades.
5. **MagnetoForce does not allocate in the hot loop.**
6. **No Python, no FEM, no mesh solver on device — ever.**
7. **Visualisation is downstream of the solve.** It reads state; it never writes it.
8. **Write physics state through the owning node** (§8a). The server API is for what the
   node does not model, not for what it mirrors.
