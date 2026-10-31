# **MagnetoCore Physics Engine Proposal**

> **Source of record.** This is the original proposal, preserved as the project's "why".
> The governing artifacts distilled from it are [requirements.md](requirements.md),
> [architecture.md](architecture.md), the [subsystems/](subsystems/) specs,
> [performance.md](performance.md), and [risks.md](risks.md). Where this document and a
> governing artifact disagree, the artifact wins and the disagreement is a bug to file.
>
> **Equations.** The 28 equation images in the original export have been converted to
> LaTeX. Five were truncated in the source PNGs (ink stopped mid-expression) and have
> been **reconstructed from context**: the permanent-magnet torque, the conductive drag
> law, and the three near-field LOD distance bands. They are marked (R) in
> [subsystems/field-solver.md](subsystems/field-solver.md) and need an author check.
> The untouched original, images and all, is in
> [archive/magnetocore-proposal-original.md](archive/magnetocore-proposal-original.md).

## **Executive summary**

This document outlines the architecture for a mobile game physics engine whose avatar is a spherical core with a player-driven electromagnetic field and latchable modules.

No open-source engine ships Maxwell-accurate fields and game-grade rigid-body contacts in one mobile binary. Field solvers compute fields but do not simulate contacts or a 16 ms game frame. Mechanics engines simulate contacts but do not solve electromagnetism.

To solve this, the required engine is a **three-layer runtime**:

1. A mobile game host (**Godot 4.x**).  
2. That host’s production rigid-body solver (**Jolt Physics**).  
3. A custom **MagnetoForce** layer written as a **C++ GDExtension** that evaluates an arcade-stable field model, injects force and torque each physics tick, and latches objects onto the core as constraints or a compound body.

Dedicated field solvers (like Magpylib) stay in the toolchain as an **offline digital twin** for baking lookup tables and checking that the arcade model is directionally honest. They do not ship on the phone.

## **Product definition and assumptions**

Working title for the physics product: **MagnetoCore**.

**Player fantasy.** A spherical core whose field the player drives in real time. Loose objects slam in, lock on, and then change how the field behaves — iron concentrates it, copper damps motion, a second magnet fights the core, a coil pulses.

**Assumptions** (stated so they can be reversed without rewriting the engine):

* 3D rigid-body world; camera may be 3D or 2.5D.  
* iOS and Android as launch platforms.  
* **Rigid bodies of categorized material. Five fixed shapes/sizes to begin.**  
* Arcade-plausible electromagnetism, not Maxwell-accurate.  
* Single-player first; determinism is for debug/replay, not lockstep netcode.  
* Target 60 FPS on a mid-range SoC; 30 FPS is the floor, not the design point.  
* One player-controlled field source at the core, plus a **hard cap** on extra emitters created by attached modules.

## **Product requirements**

Priority: **P0** ships in the vertical slice. **P1** is required for the first playable. **P2** is differentiation, not blocking.

| ID | Requirement | Priority |
| :---- | :---- | :---- |
| PR-1 | The avatar is a spherical rigid body with a sphere collider, tunable mass/inertia, and continuous collision against the world. | P0 |
| PR-2 | The player continuously sets field **strength**, **polarity**, and **axis**, with an on/off or release control. | P0 |
| PR-3 | Every dynamic object has a **material class**: ferromagnetic, permanent-magnet, conductive, diamagnetic, or inert. Class determines force, torque, and latch rules. | P0 |
| PR-4 | The field applies force and torque every physics tick to bodies inside a designer radius. Attract, repel, and align must be independently tunable. | P0 |
| PR-5 | Near-field forces are **softened** so they cannot exceed contact-solver authority. No tunneling, explosions, or NaNs when two magnetic bodies touch. | P0 |
| PR-6 | On sustained contact plus attraction above a threshold, an object **latches** to the core (constraint or compound). Latch updates mass, inertia, and collision shape. | P0 |
| PR-7 | Player field drop, reverse polarity, or impulse above break force **detaches** a latched object. Detach is predictable, not random. | P0 |
| PR-8 | Simulation holds **60 FPS** on the target mid-range device with at least 64 dynamic bodies and 8 active field emitters. Physics \+ MagnetoForce stay inside 6 ms of a 16.7 ms frame. | P0 |
| PR-9 | Latched modules can become extra field sources or modifiers (concentrate, extend, pulse, damp). Active emitters are budgeted; excess modules become cosmetic. | P1 |
| PR-10 | Conductive bodies get velocity-dependent drag in the field (eddy stand-in). Permanent magnets get torque toward alignment plus dipole–dipole force. | P1 |
| PR-11 | Designers author strength, falloff, latch, break, saturation, and radius as game numbers. SI units are optional debug, not the authoring default. | P1 |
| PR-12 | Debug overlay draws field axis, radius, per-body force/torque, latch state, and emitter budget. | P1 |
| PR-13 | Optional pulse and low-frequency AC modes for “throw” and “spin-up” verbs without a full Maxwell solve. | P2 |
| PR-14 | Offline Magpylib bake can replace the analytic near-field of a hero object with a small LUT, with a checksum so runtime and bake stay in sync. | P2 |

Non-requirements (explicitly out of scope for v1):

* Solving Maxwell’s equations, eddy-current FEM, or hysteresis loops on device.  
* Soft-body deformation of attached metal.  
* Fluid, granular, or MPM coupling.  
* Multiplayer lockstep.  
* Shipping Python, Magpylib, Chrono, MuJoCo, or Genesis in the mobile binary.

## **Physics model for the game**

The gameplay verbs are **attract, repel, align, latch, break, damp, pulse**. Those map to a small set of closed-form models that a phone can evaluate, not to a mesh solver.

### **Core field**

Treat the spherical core as a controllable dipole $\mathbf{m}(t)$ at the centre, optionally represented as a North/South pole pair on the sphere surface when objects are close.

Far-field induction of an ideal dipole falls as $r^{-3}$. Inter-pole mechanical force is commonly approximated as inverse-square Coulomb force between magnetic charges. A real-time dipole visualizer uses exactly that split and integrates force and torque at 60 FPS with Euler–Cromer.

$$
\mathbf{B}(\mathbf{r}) = \frac{\mu_0}{4\pi}\,\frac{3(\mathbf{m}\cdot\hat{\mathbf{r}})\hat{\mathbf{r}} - \mathbf{m}}{r^{3}}
$$

Player controls $|\mathbf{m}|$, sign (polarity), and $\hat{\mathbf{m}}$ (axis). Pulse/AC modes modulate $\mathbf{m}(t)$.

### **Material response**

| Class | Runtime model | Game feel |
| :---- | :---- | :---- |
| Ferromagnetic | Induced moment along $\mathbf{B}$, clamped by saturation; force from the field gradient | Always pulls toward the core; no reverse-polarity fling |
| Permanent magnet | Dipole–dipole force \+ $\boldsymbol{\tau} = \mathbf{m} \times \mathbf{B}$ | Attract or repel; tries to snap-align |
| Conductive | Drag $\mathbf{F} \propto \sigma\,(\mathbf{v} \times \mathbf{B}) \times \mathbf{B} = -\sigma |\mathbf{B}|^{2} \mathbf{v}_{\perp}$ | Resists motion through the field; good for brakes and “heavy” modules |
| Diamagnetic | Weak force down the gradient of $B^{2}$ | Subtle push-off; puzzle spice |
| Inert | Zero MagnetoForce | Props, architecture, non-magnetic loot |

For a homogeneously magnetized body the gradient force is $\mathbf{F}_{g} = \nabla(\mathbf{m} \cdot \mathbf{B})$. The game uses this **formula** with one sample at the body origin plus a designer scale.

Soft-ferromagnetic objects in v1 are **not** solved with Method of Moments. Induced moment is:

$$
\mathbf{m} = \mathrm{clamp}\!\left(\chi V \mathbf{B} / \mu_0,\; m_{\mathrm{sat}}\right)
$$

then $\mathbf{F} = \nabla(\mathbf{m} \cdot \mathbf{B})$. That is the arcade stand-in for “metal, not a second magnet.”

### **The contact singularity (must-fix)**

Point dipoles diverge at $r \to 0$. In experiments, fridge-magnet-scale dipole–dipole forces at collision produce penetration and instability. That is the main numerical risk for MagnetoCore.

Hardening rules:

* Evaluate forces at $r_{\mathrm{eff}} = \max\!\left(r,\; r_{\mathrm{core}} + r_{\mathrm{obj}} - \delta\right)$, never at the mathematical origin.  
* Clamp $|\mathbf{F}|$ and $|\boldsymbol{\tau}|$ to a multiple of the contact solver’s likely restoring force.  
* Inside the latch radius, **stop** applying singular attraction and hand the body to the constraint/compound system (PR-6).  
* Prefer a two-pole (finite baseline) source for the last few centimetres rather than a point dipole.

### **Attachment**

Katamari is the mechanical analogue: a sticky sphere grows by taking objects with it. MagnetoCore is the same state machine with a magnetic predicate instead of “smaller than me.”

States per object:

1. **Free** — MagnetoForce only.  
2. **Captured** — inside radius, still a free body.  
3. **Contacting** — colliding with core or assembly.  
4. **Latched** — fixed or 6DOF constraint, or absorbed into a compound shape.  
5. **Released** — constraint broken; MagnetoForce resumes.

Godot and Jolt provide the required attachment primitives via apply\_force / apply\_torque and fixed/6DOF constraints. Latch should rebuild mass and inertia. A core that picks up a steel plate must feel heavier and off-axis. That is gameplay, not a bug.

## **Technical proposal**

### **Architecture**

MagnetoForce is the product. The host and the rigid-body solver are commodities.

**Tick order**

1. Read player field parameters.  
2. Broadphase: bodies in field radius (existing Jolt overlap).  
3. For each body, evaluate $\mathbf{B}$, $\nabla B$, material model, softened $\mathbf{F},\, \boldsymbol{\tau}$.  
4. Inject into the rigid-body solver (apply\_force in \_integrate\_forces).  
5. After contacts: promote Contacting → Latched; demote on break.  
6. If latched set changed, rebuild compound or constraints and emitter list.  
7. Solver integrates velocities, contacts, joints.

Godot documents \_integrate\_forces and per-tick apply\_force / apply\_torque as the correct pipeline for this job.

### **Layer 1 — Host Engine: Godot 4.x**

We will build the game using **Godot 4.x**.

* **Why:** Open stack, first-class mobile export (iOS/Android), and perfectly matches our need for a flexible physics backend.  
* **Integration:** The custom MagnetoForce logic will be implemented as a **GDExtension (C++)** to guarantee native C++ performance in the physics loop without requiring a custom engine build.

### **Layer 2 — Rigid-Body Solver: Jolt Physics**

We will use **Jolt Physics**, which is standard for modern Godot 4.x projects. It is a highly optimized C++17 solver that natively handles:

* Sphere, box, convex, compound, and mesh shapes.  
* Contacts, friction, restitution, and continuous collision detection (CCD).  
* Fixed, hinge, slider, and 6DOF constraints, along with breakable joints.  
* Fast spatial queries for the magnetic field radius.

### **Layer 3 — MagnetoForce (the custom engine)**

A small C++ GDExtension module. No Python. No FEM.

**Data**

* Core: pose, radius, $\mathbf{m}(t)$, mode (DC, pulse, AC), latch radius, break force.  
* Body: pose, velocity, material class, $\chi$, $m_{\mathrm{sat}}$, volume, latch flags.  
* Emitter: extra dipole or two-pole contributed by a latched module (budgeted).  
* Event: latched, broken, saturated, budget-culled.

**API**

MagnetoStep(dt, core, bodies, emitters) \-\>  
    { force\[\], torque\[\], latch\[\], break\[\], debug\[\] }

Godot maps those arrays onto apply\_force and joint create/destroy.

**Evaluation budget**

* Default: **one source** (the core) → $O(N)$ in the radius.  
* Modules as emitters: hard cap $E_{\max} = 8$ (P0) / 16 (P1). Extra latched magnets keep collision mass but stop emitting.  
* Spatial query from the physics broadphase; do not write a second one.  
* Skip sleeping bodies outside radius.  
* Field visualization is a GPU debug/VFX pass, not part of the force solve.

**Near-field LOD**

| Distance | Model |
| :---- | :---- |
| **$r > R_{\mathrm{near}}$** | Point dipole |
| $R_{\mathrm{latch}} < r \le R_{\mathrm{near}}$ | Two-pole pair on the sphere |
| $r \le R_{\mathrm{latch}}$ and contacting | Constraint takes over; MagnetoForce attraction suppressed |

### **Offline digital twin**

Keep Python/Magpylib strictly as an offline tool to:

* Fit arcade $\chi$, $m_{\mathrm{sat}}$, and falloff tolerances.  
* Bake LUTs for non-spherical hero magnets.  
* Regression-test that clamped dipole forces stay below the contact clamp.

### **Performance envelope**

| Budget | Target |
| :---- | :---- |
| Display | 60 FPS (16.7 ms) |
| Physics step | 60 Hz fixed, 1 iteration of MagnetoForce per step |
| MagnetoForce | ≤ 2 ms |
| Rigid-body solver | ≤ 4 ms |
| Dynamic bodies | ≥ 64 active, 200 present |
| Field emitters | 8 hard cap in v1 |
| Mid-range SoC | current iPhone SE class / Snapdragon 7-series Android |

MagnetoForce should be a tight SIMD loop over the overlap list in C++, not a GDScript scene-graph walk.

## **Implementation plan**

### **Phase 0 — vertical slice (about two weeks)**

* Godot project exporting to one iOS or Android device.  
* Sphere core \+ player strength/polarity.  
* Ferro cubes: gradient attraction, softened near field, no latch yet.  
* Frame-time HUD.

Exit: 40 cubes slam into the core at 60 FPS without explosions.

### **Phase 1 — latch and materials (first playable)**

* Latch/break state machine.  
* Compound or fixed-constraint attachment; mass/inertia update.  
* Permanent-magnet and inert classes.  
* Debug field overlay.

Exit: player can build a small clump, reverse polarity, and throw it.

### **Phase 2 — modules as the toy**

* Latched objects as emitters/modifiers (PR-9).  
* Conductive eddy drag (PR-10).  
* Emitter budget and cosmetic overflow.  
* Designer parameter sheet (PR-11).

Exit: three modules that play differently (iron plate, copper ring, bar magnet).

### **Phase 3 — verbs and fidelity**

* Pulse / AC modes (PR-13).  
* Magpylib LUT bake for one hero piece (PR-14).  
* Device lab on mid-range Android.

## **Risks**

| Risk | Why it is real | Mitigation |
| :---- | :---- | :---- |
| Dipole singularity vs. contacts | Observed in robotics plugins | Soften, clamp, hand off to latch; never evaluate $1/r^{3}$ at contact |
| Compound inertia feels wrong | Clump centre of mass drifts; camera and control fight it | Recenter pose on latch; scale player force with mass; optional “trim” assist |
| $O(EN)$ with too many emitters | Attached magnets each act as sources | Hard cap; leftover modules are mass only |
| Arcade vs. “real magnetism” | Soft iron does not reverse; dipoles do | Material classes are the design, not a bug. Do not hide them |

## **Recommendation**

1. **Do not build a rigid-body engine.** Use Jolt via Godot 4.x.  
2. **Build MagnetoForce** as a C++ GDExtension handling the dipole/two-pole field, five material classes, softened near field, latch/break, and budgeted module emitters.  
3. **Keep complex field solvers off the device** and strictly on the authoring/CI side.  
4. **Gate the project on Phase 0 device FPS.** If 40 ferro cubes cannot run at 60 FPS with a clamped dipole, stop adding Maxwell fidelity and reduce $N$, radius, or solver islands.
