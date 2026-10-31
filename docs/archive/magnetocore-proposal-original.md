# **MagnetoCore Physics Engine Proposal**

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

Treat the spherical core as a controllable dipole ![][image1] at the centre, optionally represented as a North/South pole pair on the sphere surface when objects are close.

Far-field induction of an ideal dipole falls as ![][image2]. Inter-pole mechanical force is commonly approximated as inverse-square Coulomb force between magnetic charges. A real-time dipole visualizer uses exactly that split and integrates force and torque at 60 FPS with Euler–Cromer.

![][image3]Player controls ![][image4], sign (polarity), and ![][image5] (axis). Pulse/AC modes modulate ![][image1].

### **Material response**

| Class | Runtime model | Game feel |
| :---- | :---- | :---- |
| Ferromagnetic | Induced moment along ![][image6], clamped by saturation; force from the field gradient | Always pulls toward the core; no reverse-polarity fling |
| Permanent magnet | Dipole–dipole force \+ ![][image7] | Attract or repel; tries to snap-align |
| Conductive | Drag ![][image8] | Resists motion through the field; good for brakes and “heavy” modules |
| Diamagnetic | Weak force down the gradient of ![][image9] | Subtle push-off; puzzle spice |
| Inert | Zero MagnetoForce | Props, architecture, non-magnetic loot |

For a homogeneously magnetized body the gradient force is ![][image10]. The game uses this **formula** with one sample at the body origin plus a designer scale.

Soft-ferromagnetic objects in v1 are **not** solved with Method of Moments. Induced moment is:

![][image11]then ![][image12]. That is the arcade stand-in for “metal, not a second magnet.”

### **The contact singularity (must-fix)**

Point dipoles diverge at ![][image13]. In experiments, fridge-magnet-scale dipole–dipole forces at collision produce penetration and instability. That is the main numerical risk for MagnetoCore.

Hardening rules:

* Evaluate forces at ![][image14], never at the mathematical origin.  
* Clamp ![][image15] and ![][image16] to a multiple of the contact solver’s likely restoring force.  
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
3. For each body, evaluate ![][image6], ![][image17], material model, softened ![][image18].  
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

* Core: pose, radius, ![][image1], mode (DC, pulse, AC), latch radius, break force.  
* Body: pose, velocity, material class, ![][image19], ![][image20], volume, latch flags.  
* Emitter: extra dipole or two-pole contributed by a latched module (budgeted).  
* Event: latched, broken, saturated, budget-culled.

**API**

MagnetoStep(dt, core, bodies, emitters) \-\>  
    { force\[\], torque\[\], latch\[\], break\[\], debug\[\] }

Godot maps those arrays onto apply\_force and joint create/destroy.

**Evaluation budget**

* Default: **one source** (the core) → ![][image21] in the radius.  
* Modules as emitters: hard cap ![][image22] (P0) / 16 (P1). Extra latched magnets keep collision mass but stop emitting.  
* Spatial query from the physics broadphase; do not write a second one.  
* Skip sleeping bodies outside radius.  
* Field visualization is a GPU debug/VFX pass, not part of the force solve.

**Near-field LOD**

| Distance | Model |
| :---- | :---- |
| **![][image23]** | Point dipole |
| ![][image24] | Two-pole pair on the sphere |
| ![][image25] and contacting | Constraint takes over; MagnetoForce attraction suppressed |

### **Offline digital twin**

Keep Python/Magpylib strictly as an offline tool to:

* Fit arcade ![][image19], ![][image20], and falloff tolerances.  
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
| Dipole singularity vs. contacts | Observed in robotics plugins | Soften, clamp, hand off to latch; never evaluate ![][image26] at contact |
| Compound inertia feels wrong | Clump centre of mass drifts; camera and control fight it | Recenter pose on latch; scale player force with mass; optional “trim” assist |
| ![][image27] with too many emitters | Attached magnets each act as sources | Hard cap; leftover modules are mass only |
| Arcade vs. “real magnetism” | Soft iron does not reverse; dipoles do | Material classes are the design, not a bug. Do not hide them |

## **Recommendation**

1. **Do not build a rigid-body engine.** Use Jolt via Godot 4.x.  
2. **Build MagnetoForce** as a C++ GDExtension handling the dipole/two-pole field, five material classes, softened near field, latch/break, and budgeted module emitters.  
3. **Keep complex field solvers off the device** and strictly on the authoring/CI side.  
4. **Gate the project on Phase 0 device FPS.** If 40 ferro cubes cannot run at 60 FPS with a clamped dipole, stop adding Maxwell fidelity and reduce ![][image28], radius, or solver islands.

[image1]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAADYAAAAhCAYAAACSllj+AAADaUlEQVR4Xu2XSWhTURSGWxWtomCVbJrkvTQpRAKC4LhwBAcsogvFKrhQ6NKhG904oF1pQTcqKLpwIYgiKu4UB5xAu7FrhyKOrYqx1BZRq/6nObfe/O+9NpXWV+F9cEju/5973zlvuHkpK4uIiIj4X3BdtyOVSp1kvT8cx5mPeYdZHzHU1NTEUGALGqtgbyAw7xca3M566KCoE1Ic60x1dbXLmoCTMRnz27FOjr1QkaYQr1i3QdGVmreVPQH+PsQV1kNDzjKK7ZSzzp4Nci7pLbeUPYP611gPBb0NT7NOjEZOHvGtqqpqApsGvaID3tLDDoqol0KSyWSGPRtczQbJw+d+9mzkapXUGBa6jsQHiGeINuxc41TfjPFxxHvxMV5jTSuHdgRxCwd6iXiUyWSSlt8Hck71Vwi8lYhaxG1t7ADWW4VYxrmCPGeSl0gkxrNXhN4mLyRZF96Cz27sTnNgj4K/zXgaTxH5WCw2Uebj+3PjIfcOLS/+d/FYV8pxvDrERrOGjutwhRdwsoBjpPVYA2/9SFxiFtbFrxovl8uNhdZh+V/gzzA+vh+0vJ9GNxiPdabUPOfPztnIngecndlmYUw8w75buFV7/Xg8PtX2kL/eeH6FBemEbByS182GH8jL44SeZ90DGptlFbeHfWj3gwpEY+usuR4/SLeR217zbrDnB/JaETdZ94DiZlrF7WQf2r2gAoeiMayxS/N2s+cHrtYTqYl1D3ZjslmwL4sEFQhtrfECfF/dYgz8TkSXPM9s+uEWNqSzrHugK+Z5nXGHsTGc/XmaU3QbQl9kjw3ZbHaS5h9jz8MwN/bRTzfAuyw+GllsaXvxOzXFSusDeXMlH8/lcvaKkKYQm6zimkQTT36rtOnHxtf8Xh8HmWY9H30+Dpo16yPnguhmzMC7KH46nXZkjPwVGPdwngHr79DjVLJXBJI+I9oRbzTaEJ/Ecwp/8D4g3iFeqy/jLvFRRLPOfauefMpWfNes7+gPKnbe1UZj4DdKDuIr5jawb6N1BJ6ofwoKaUXBh1i3QU6tE/AaZaMn4AfroYCmKqQgfG5gbzDoW5A8XwvZCw1trJn1wZAqvJi3sB4q2OWmo6gO2a7ZKwVH3+pZHxHIM4TizrFeCpjXgzjK+oghVfhb9JD1/kB+099e6YiIiKHnN6XUVtxYISnDAAAAAElFTkSuQmCC>

[image2]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACUAAAAgCAYAAACVU7GwAAABm0lEQVR4Xu2WTyhEURSHx6AkwuJt5v1/MzUsNUtLShQLrImFsrC1l1I2lhZKFpolC0sbVsqCElkrarZYsMN3dKdmzhQm9d6o99Wvc+89595+77777kwmk5LyPY7j2L7v7wRBME48RB8MZ3VdrGDiwHXdaWlHUdQnpjzPm9d1scIOLWJiWdq2bTtiirF1XZcYmJszOxXpXOzITmHmClXy+byr84mAqQEMDREviJc6/2dYdOMnhWHo63lVyB+hl2Kx2KtzsVAqlTo51Cs0O6pj7NamOVcjNaUNZClYo3CXOCUDlmX10D9lwRPUryf8FtZYEgNoojrGesf072rrGqBoi6In9CwL0A+It6iM9tB1puZJm8HcSzL/67KkPYze0KQqrYeCe4ns0r6YQg+FQsGSC8/03+V+UdOagjVCnnWBOEPs0nlNO4Xb0iDeGBOz0sfkqumf10+JEWNAfpdah5Yzlcvluo2pR51LDM7PqDFV1rnEwMyZmOLLGNS5RJBbF0OvqKJzicGrG5Ndkleoc0nSJn9V9WBKSkpKyj/iE6+UZcdnLhVNAAAAAElFTkSuQmCC>

[image3]: <data:image/png;base64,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>

[image4]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACcAAAAgCAYAAACRpmGNAAABd0lEQVR4Xu2UO0/DMBSFW4mBEYmNPJwoA1N3WPkZDAywsrIhGBATL6k/Akb+AO+H2JhYUSf+AhQG6LHqhJtL7FqWi1Dxkc7Q+934HCWVW62goKBmCSHW+GzcStN0yyoXS8d8Nm4h88wq12rJs5B5bpVrteRZyLywyrVa8ixkXlrlWi151l8vd2WVa1rKsmy6KIqEjaeiKJplM6q2fI4PqXCVXJtyK/El/D6Fv4hf1fwDfoOfGN+BF+EX+Bm+JayXJMkcPV8K5W+EY7kleIMEyEL7cBeHzqiddcKl3+EHckafsL3v04dyLleKhfdMHGELjHUJ71OmuHy7jbk16ZZoOLxr4pzhP3VE+CfnmN0JTW5NuiUaDq+aeAM7HMHvhSa3Jt0SPRxvYsXEG9jBCO6vHLxs4g3sH5bL83xeDO+t6nB81u04jjtqX7IaL2eEn3CO56MyQ7iWEz8v4dKPivN5ZeA2nxFvkgy3cr+hUM5VoZyrJqNc0KRoALnt/Bocm+RHAAAAAElFTkSuQmCC>

[image5]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABkAAAAfCAYAAAASsGZ+AAABfElEQVR4Xu2Uu0oDURCGjRfsLCwEJZu9BQUvCMbC0t5CwULfwwfwCQQLG1/AFxDFQlAkdhZ2gqDgpTBFKiu10O/g2WEcD1iYkGZ/+NnMfHPOzO6eTV9fqVJ/KUmSJZvrqKIomo3j+JVGy5Z1RGzedg2q1eoc1yf8Zmv+Je5gkU2f0zSd9/EE8TVet7Xd0KBN9F7c+hE+xzfumddqtWmX5yVvEu/gF3xJvKaWVYg3yJ/hFr8vuG4p/lPAT21/klIfv2vGANt+zaHPtTTP83zM7i+q1+sjuhhfKdwff9+NcHfSFNeDtgkHNBM1Go0hvUmWZZOakzvVXDPPhTHAqOWF3LRFYdNCHtOJ4h+W6yZ43HJRUcRL3A+w44LT8DHApQnrE8tFqnAvwKQJvg9wacIQmeWioohBdgNMmsBvA1yacDpzy0VdbQJY8C4KD1zsGEd72LOm4g8u5449j2bGrHVDrPK9RLaJFGiDKvwxTtm88gq+C+Sdf73XUqVK9VhfVGvBFScthekAAAAASUVORK5CYII=>

[image6]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABUAAAAhCAYAAAA2/OAtAAABP0lEQVR4Xu2UvUrEQBSFt7FS7EJEkkzQCJZCKrHRwgcQtLOzFLGz9xkW11qx0Uo7KxsfwFZsxM7KYi1ExZ9vdDfcnEAIYqU5cEhm7plv7kwgnU6rVr+vJEn26+yc6+E93GW8xXNJGRWlaXrgTfgBfwxt5g/xEe8nto5flVURoSu7SOtezK/g52GGzlc1U1ITqNfgCoqcq7uOplCuYU6gG5op1BRKp9sm1w+CYEwzhZpAwzAcpXZrcpuaKUmhHPPMm87OGV/ga1PvRVE0o4yKFFpnNlrL83xEGRU5gbJwyjuO42nfFV3P4l1qj4PMPbVJ5ZSkUK1b2RwbHWu90E+htdm/B+XjrQu0qxkPm/fmwm8k/DUPZIHaIs9lfMrcu8lcZlk2rszKUYz94jf84r7/TE+4j++A77DRhLJatfrX+gREm9aE6PX0bQAAAABJRU5ErkJggg==>

[image7]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAHEAAAAdCAYAAACdSIPxAAADHklEQVR4Xu2YW4hNURjHz4wiwttJnc6ZfW4ZDYnjVsiLJEVqJOXygmF4oGiS8sQTXlySFwqJN0/kEvJiJCnCSPIi9zSNZMhl+H0za2vN1x6zj+acOQ/fr/7tdb7/unxrr7X3XjOJhGEYhmEYhmEYhmEYhmEYRm0RBMEvtF7HNdT50NDQcErHh5xsNjsH7WewK+gq5Wu+JE4ylymfzufzE3X74YKcLqFb6Ck5viRUJ3HKa4kdQXfQTXTUa1bPPFYRu4HeuvY7PT8WtDmGenTcJ5PJzKJOe2Nj4zjtDRmFQiHDIE/Q7zJ0QvczXJDLSfTKy20N+iqbEntEsVgcpXJvQx/xW6U912med051H4c6acum2aUN4p9Qu44POQzS4U0ijjpIOK/70VBvSUTb2JLNpfscCPJZpNpf8H1+f/N9Fm6S8kPvSzqdHu17cWD849Lej/F7Lrpd0ScwxCX/nUSWysA8/jO5rnbxs8RniCiXZNcm3OtqMFKp1Bjqb6Hd1iiJ57RZxBgtxDeiDUHfdybWOAJt57l8RV3JZHKs7wdqo/qe8/965JLVfgzkaZRX6x75QT7zKX+uygIOBAk8kgnlcrkF2qtF5NXpLUSb9ok99PznEX7oyWtxsvbjQh6HXT+V/QYOBk/ilHBCLOIE7dci5DnbW4Rt2if+wFuoxxF+6Mmcp2o/Lizicvro4XpIe1WFJF64m3FXe+Uiryb6yv2PdF//Qi3iJu0H/RfxfoQfeqLp2o8D7ZrRdfmmMu3d0peuUzW8yZzRXjlwM5epm1OW5I2g+xwItYgt2g/6L+K9CN8fu+xFpM0K9MM/FMlpldgBv1616D0uOzVrs1YZzkVkvJW0uSh/ymiP+A7pU8crijtV9U4mq47htQq5lsh7nbcI+yQmHjd2vJTRM8+Xk2pJDh7u+y9+6InkZB7rdR64J7CpqWmk9kLIbTt1Dup4xfBOeT+1V6uQaxd6j147vUOd4jGfxZS7g77/yoS+lLu5uQuDvu9/J3rjPLlKX+f1OFFQby+Xeh3XyIFHNpqOVwwZjB2c1HHDMAzDMAzDqCh/AIiTc8yheKvGAAAAAElFTkSuQmCC>

[image8]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIwAAAAdCAYAAAB4+oTYAAACSUlEQVR4Xu2ZPWsUURSG8wEBtVEirO7X7C4quFrENIKgraWWSizs8gMsBBULG7FWEMEmYKr0Fn4GFRT8B2IqCQFREESNEdHnkHvD5ShjdsPAyLwPvOzcc849d2HenY+7IyNCCCGEEEIIIRzdbrc2jJg65nuJCpBl2a9h1Ol0TvpeogK0Wq26CQM8Sw0R4+12u8f4IJpBLxPDzPpeokJggAepYXw+gomOh5p5nxMVYrOGMcgvohc+LipEnmG4LZ0j9i6Oeeg9wfhnv9+fSOtEhcgzDONrqWHq9fpuxmvNZnNfWvcPxphzBN1lrRvM3eYLIrVabQcmvU7dnM+JkuANwwndT+wox89DbMMwg9JoNCaZv0q/O+g8x6/iOphve6wzE4X4B+r2pD1EyfCG+YuGNgxzb5r5XOxT6PskXG3sCvQQLaYmEiWlKMP0er02c7/7eHjb+ma9uf3c5vNSON7la0UJ8YZJUqOMXw9rGObdR7d8PJKuyXc45fOipOQYxt6Srm7BMEvogo9HWPdNWHPJ50SJyTMMuZ3cQg6nsc1Cr7cY7qKPR8jvRT9kmv+MPMNsBXo9tmcUH4+Qv1fEuqJgijJM2LP546HXYM3T5L5k6/9V2V6Prb1qG4O+VpQETtB00MbeSFCMT9uejJ83CPS4zFXmUBrDLGeIf0UzITTO8UJY2ww2mtaLkpCt/8I/ohW0nMjG70P+kZ83KPS4gj4HQ9gb0Ryv3Ad8HfEp8k9jnc+LajEerizHfMJj+zTUnvVxIYQQQgghhCiM31np+YD2EG/ZAAAAAElFTkSuQmCC>

[image9]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABsAAAAdCAYAAABbjRdIAAAB1UlEQVR4Xu2VO0sDQRSFI1goCCK6zeax2TWCiK8IihYWYuuPENFOsBLFwtIunZ2F+AiCAR+goK2FWttY2IgPEG2FgIV6rpkb7l6SMJGU+8EhzJwz987OPhKLRdSJ53k56ACa0F7DSKVS69AJj9HsHfqRmYaBRk8o/izGK9TMcZw2mSuTTqeHEchCI0JZ3/eHoMFkMtkPuXodgdwydM1jNJumZtCUzP2RSCRajWmjB9d1u3QNCTa+Slk07dCepImLaoPAvI9CdybzoX3GNLrU8yEQ6KvVjIA3XyuDox7Fhk6hFu2FQIE9UyivPQbFJqs1w9w9lOMxst3SD2GeKjqCBe0x8DYqNTP3fU3O0UMnx2VgzJoiL9pj4N2YzCPki/lN3oCUXBsCO942oX3tEfJ+ZjIZR3q6CUtmQuhgBRVxVD163b/govQO0fsRBEE7KR6Pd+KIx+EdQd/Qll5bN9xMzwvkO9isTWtwJYFFM9rQl8mdac8aLJ4zRd60J/FKx0i5W+1Zg8Wvpsii9iQmQ+/hjPaswM3v5SJ42ga0z+DLP8Y57VmDxedUAE0PtUfgKpbgF80VXVT7m6mJV/oOHvNuvdJXoQDtovEOfvP4vRL+p64RERFRlV8kNbmDLbnJFQAAAABJRU5ErkJggg==>

[image10]: <data:image/png;base64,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>

[image11]: <data:image/png;base64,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>

[image12]: <data:image/png;base64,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>

[image13]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAEEAAAAgCAYAAABNXxW6AAACbklEQVR4Xu2Xu4sUQRCHb13xFYmPg9vHzL4wWNBIBBM5fKCZmIiBJiqCCEYGaiQGImZ6gaCBmQae/gU+MBXkQDQSQVDwOIVT0EBE1q+YHpn7ubfTyO5wnP1BMTe/ququru3t7RsbCwQCgUDgv6BWq22N4/h+o9F4yfNipVLZpDHLGhbdw96n71EU7eP9B8/D2bhlCwvdY03geSyro93APrXb7fGsvhQpN5vNXSr60ul0Ntsnjt1Vn+F2yEfVlxTWACtUdV/IPWf5nANX1We4Jgwcf4Ub5DaDHDSBw2Qd74/NqtXqRk0YBcx9nUdZdR+o860tkq/CWfUZuU0g8QoBX7F5C2TRNZ4z2D3sFvaGE3et5g0bdsMOGnFEdR+o8afVTv5p9Rm5TYiT07TkFmzBs9gEtjtNplFdzRsFzPUBe6p6Hmmd2En1Galf9ZSy24YW+MIt+Kh7P+6SXy9MGR3MtRP7Qk3r1TeITBNOqM/Ia8IfvAMXgcIvkf9gSNYzq9fr23WefhD7zeL5AE+pz0jHU/0vvAMXgdwping2DEtrobGTOk8/iH3ncs6oz/BaG5OtcYFz6isSu+JSwytsQn2DIP6hq/+y+gzfJky6wGn1FQnzz1DLc9XziN35xS66qT7Dqwlxcifo8TO1TX1Fwc/wBluM6r6Q+wSb4/a4Oqu3Wq0trgnXsrqykoDv2Gf+LqmzKNgBF7rd7irVfWEX7LXFMs75rI42jc3b/SerLyB29wGSD6ivKKLkv73B29WDKLn4/XIH7B23A2Y1rh8lGrBfxSJx1/RDqv8LjNOMk5/ZR9ZcG1tjAoFAIBAIBAKe/Aa0P9dNJi5Q6AAAAABJRU5ErkJggg==>

[image14]: <data:image/png;base64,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>

[image15]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACEAAAAgCAYAAACcuBHKAAABRklEQVR4Xu2Vv0oDQRCH8wzWd7d3WvsAaRL/W4mFlaUPEHyHgFVIY29lqrR5iWAvKFba2AiWChb6TbiDYW/R49hNDOwPhtz8Znb2y91e0ulERf135Xl+YXu+VBSFQTPbr4mmie35EhA95n/bfk02BPmNLGwTeo6Iu9x3+TWZOsQV8VDGh9pErsV7Ip6JV1VbRJIkG3oWEDvia88p88vjoDZXm8zteqUsy16kh01PtY+3uzQIamfSA8zA8sNCyKHjm5+r3gn5VPfg7QWFIB8Z9fpxFy6BuNM9ePvBIBi+Sf6pIVyi78A3xCNDT/gcE++lt3SIL+JN5U0gDn1DLB4HvwXbcgCbQHB4j4JAqNrtXxDAHoeGGK4coonWGyJN0y28bhn3CkKuK7/LBrle51JrCNP8r/xar3OpNYRPRYhKEaLSekFErVo/CXXmTgLzIvoAAAAASUVORK5CYII=>

[image16]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAB8AAAAhCAYAAAAh3nDkAAABLElEQVR4Xu2TQUrDQBSGu9CdqF1km0lCoAcIKD2CuOwF7EbBG7jSVmuh664LxX2vUoTSYxRvUP9ABob/zQQsLxuTDx7p/C/zvmZIer2OVpMkyQNnGhhj7jkT4KYvzjSI4/iVM0FTcpzoG2eCBuUTzgRNyTF3ypngv8rfORM0KP/gTBCSI9+jjn+oBe2fuWsvxiPHm3rrGV5b+K4f3RnmFDnW23IY/sBTmqYDXK8xuG8lWL9kWXZVVp7nl1EUXbj7LdjzyZnAI1+hlm5W5fYp77jnA/I5ZwKWBzhz5Ck3fajJq9MoxTvuhVCRF0VxjnsOlXzD/RAqcrxga3vk+D3mfggVOfo/Vo4acj+EltyKv7lXh6oc3/wN9+pQkZ9KJ6+l1fJnzjTA3BFnHe3kFxF4e1uJEGCZAAAAAElFTkSuQmCC>

[image17]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACoAAAAgCAYAAABkWOo9AAACZElEQVR4Xu2Wu0scURTGNygJaGtYs+zu7MI2bhss8g8khQiChRZJinRiYZEmwUC6FBJQSFIkkYBgkUoL8VEFYdPEQoiCCdhEEEGDQiAPXV/5Dnuu3v2YuXdDtrw/OMzM+b5z7mMeu6lUIBBoHlEUPWlGcF9DoVB4DH3U8sr5qOQRj3D+EDEMawvX1gHTD8T5f8Y69zXEeJPiQCbO9ReUSqXrMP1S8xliEvEWRa+TAvob8eXz+fc4bqZ8u5G6nDDnDUZHz2esXQBx3NcoDtSNoOYB5xl4bvj6Q6uqZ5u1OqwV9bIWB3Z2yDWwDXwvtP8yawZoR+JB3zXW6jArwkQ/sRYHvFuIHc7HAd9n7f2UNYPZKMQYa3Vks9kSTCdqrrBOtMCzl8lk2lhgsEN92vMP3odrrINWaPPq2WMxFhintcB5S7Ez95xvqAV8E9rzA2sC8ouqzxWLxYj1RMxEEbdYEzDwgG8hNlHtSyL95DO4j/iucRDVHrcZLPw+13mxJrrAmoD8ugzK+SRMv3K5fJW1dDrdDu236NiAO6w7yeVy3dZkZ1lH7ieezQ7OJ2F6cd7iCvRv6ltl0QluxZIWntl5XPcgnts5F7KgBiZqj3fKmhczAKJLrvGg3/YNyMD/Snt8ZM1C3vpD9X1l0Ys10Wm9riCO2OcC/g3p4fpZhN5vjfWSdS/ycJsGOJ/C8RjHAvuSwOTuan1VXhrWBbTrNGPAf5P1hkGjFW10injHugv9wyK1sbcdvQeh7arnC+v/jFkx55OIas/bcXT5/bRDcrJo+X7Kj4v3D03D6ABVzgcCgUAg0HT+Ats1GXbqIfgpAAAAAElFTkSuQmCC>

[image18]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAC8AAAAhCAYAAABJLfLcAAAB5klEQVR4Xu2Xv0rDUBTGWxXEwUkcpGluGoJF0UlcFJ1E8BkcBPERXERQxLfook/gKqhUEQcXQeniIDhIFYROouDgn+9gAienTdq0aWLh/uCjyTn3nPslvblNMxmNRqNJjEKhoNqR7JMKSqmfdmTbtil7JU4ulxshwdA1N+fFIcM0TRuxVejOy+fz+QXZKzVg6Iqbl3kPy7LW3DHbMpcarZoHWeSfoJJMpEaYedztLeiSjd2A7vmYVAkzjzV/IMzPQTUcZtmwqPSj7yH6nEJl6By6cEXHJModG4YxJIt9KGEemsCWuIjPCp1z852Cfm9irlDBx7Ls4UPVm/cpLvPYpWZl72ZC2YDs40MJ8/RV0V4O0yd0Hod5LJN59DorFovDPM7mHuPxlpHmvbjjOIM4f4zDfBDo/83njEyQeTdX6rL5ujkjEWYed38Uy8jhsbjA0hxvNGckwsx3EzwHOx3P2al51Ny4tSsyFwR2nik255fMNwVXPkNC8S0378VJrbwCs9qyzAWBsfus7kHmm4Kid6gGPUNVphfoFfqgX1hZJ8GYXfX3zkMXPinzjWBLpkrPlcwnDpnBwz0t4wH04QKWaDuWiVSA+SMZ6wnoTwu978v4vwd3fBP6lPGeAHd8D+bXZVyj0Wgyv+ni/bH37yxSAAAAAElFTkSuQmCC>

[image19]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABAAAAAgCAYAAAAbifjMAAABTElEQVR4Xu2TvUoDQRSFIyIiBhFhWcH9xbUW3MZGGwl2CiksLHwMH0DwOSytrC1FRCxSWGltJxYWFgbUSPwuzI6TOyYR7GQPXHbm3HPP3PnZRqNGjf+FLMt20zTtEKdRFM3ovIskSbaKopizBEX7RI+4JfrEXRzHy07NAMh/So0lZHUcp2WM+54x6VvBt24d/pXhpM65mBhmAPfMApea94CwKwZsY0fmnMkC83s6WNTaH4H4TAxY7cTMb4hHrRsKs6Icqmylk+f5ptaMBYUXxqCnc78C7R8agzedGwuK2s4WvNsYCQrWiPOyLKccg5H3bsHhrVDwFIbhrMwZv4sB22lprQfueB7xAyZLFUfhgeniw+U9yM+D6Eo6cPkgCJrwL8bk2M0NgGSXV7eheYG8vuosGGd8j3gXq1YgPxH8tlPjgaLrykQ60vkaf8QXS0lXyHNjXUYAAAAASUVORK5CYII=>

[image20]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAC8AAAAgCAYAAACCcSF5AAACnUlEQVR4Xu2WTYiNURjH7x0fw8aUFN3ux3s/0NwizV1IRJJkZc0sUBNRslKaBQslFkxWJpGFDQskkoXsxlcoY4fEhnzH+DaD3+M+j47jfW+N0Vvq/OvfOef/nI//857znvfNZAICAgICAgICYtFWKpW2wZNRFG00kfr6YrHYD48S63b0GWg70G7Bs7QnWSx1sPheTLyBL+F30TDXoD4ED8O3qo+TmOrP6HOc8jPjB/P5/OTfJk0LGHhEkaU8JCaFGNpu8Xq9PhHtixi15AyYnqljTrl6Kmg0GhN4gn1Sx8BVNX7C6zYe/ZvE6LvbDZTL5dmqX3D11GFP3ddJZpMmtcePYfqgxlb7sVSRZF7PtsRW+jG0e7Ir7MB0P/a3qFarBV9rCbkx1OArP5aUlOyE6CS31Y+NBcy309daAhNLxQiGzsTEYs2jPRS9UCjktN0j74DfbzSoVCodzPPU11uCAZfU/LyYmJgfTtB/JUX9DkWWOVZQfyc7EjW/FddIaq722Sdj0BZS9sKLGb2CxTj97+q8t4U2dyLkxqHje/icZtaN2VUoBlxd4Jpn4VksvFb1m/C09WOOmmP+hY3Rtsyx39r6ffljlxPBgGVqcHlMbAOxD7DTj4lBS4B+/Y5+RPVhuIuk5rvjBFHzK72I+FfX7KjNZ3SrfdHQ6hzzVOfIk/W0qRg4Z4mpmZ9HA7RhcAvaJ3gZjozV/D8Fi1+p1WpTrM2DWVLUj5gmM+D0ld0RbU0ul5tG2eWaZ+w6q6cCFv8IezztmJZyKRxwdDEu2nUSrMu745lfZfVUwOJDGOmjvA8H4GuLRc2v9RN4Hj6AC0rNH8LN1odjupj2Y3jDtNQgN5SUeot1RjG/zPKuyA+f1Dli7X6c5CtxekBAwH+KH1j52fZ9vZRFAAAAAElFTkSuQmCC>

[image21]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAEAAAAAgCAYAAACinX6EAAAEBklEQVR4Xu2YbWiNYRzGz7a8RN5fZm/nOXupMT6MlXxBKW+lfPBBStRGKCIUsiJFSlKE1LYiL8UXC4mSsg9GXhOyNSGMEm2GYS+uv3P/63btuZ89Y8e+nF/dnXOu67r///u5z3Oe55wTiSRJkiRJgsnNzZ3qed4T1nsb9LgZjUb3sP5PxGKxYhS9guJfMDrNOI2xiLN+YP5wZOsLCwuHsKcgsw2Z7Rjl5nEWZwSsYynGFuRXI1Mqj3i9DlaKZqDvgr7Kmvb3oNg5c8AXMcrQrARjpdE6CwoKhvIcIhW5yxiT2bDRetb4gIMY6JN745PtpFgatDbMn0d6eFCgxhRfwZ6CBhtM5jp7CrwOjFbWXSD7DqPJ1L3HvgKvEeM16wq8k1KD9VDgXR1jFtDOnk1JSUk/k3M2Mn4l6w7kbDmBcTBk3SOsK3KmSiYnJyeTvUAw8ahMxLt7Gy9T2Wd0oX6N5LPpBbyLjJxReXl5UXmudTEyOCeIl5+fP5Z1G2TKML5lZmYOYs+JFz9lZQOK2fNDF4r8TLJSoNXBO0S6E2zYeX2udaHtsDMKvMesMchMkBq4A81hzxcseK82Zs+F5jHKSZfdl+aerbuQDbf74vlGrQ1vsZ3Fpsz2Qt6BTI07rHehqKioP4KfzYQG9l1Yi1xi6/pRsrUgkF9v52PxW2eLqV9jZ/F6N07r0bbmwswPvJb9BqH91sEsZN+FzsGFcwDp70W3tSCQ/YhRYWu4rkzS+qqlp6cPxusfdi4Inu8Eoacm3IYL0TD2/cAC810NoH33011IVr7k+OnGGyGv8ebM7WndUHkNYtSy5wLZejOn2ccL19jgOT520F+aWs8j8dtkLcYDzrkIvQ4NYoer2fMDF7cZ1pyd7IduHEcOrIpFAbW3ai2cBQvw2IbHA5xzEXodCD0yB3ODPT+0MMZa9gTPfJtj3Q/kNqFvjHUFfpXpJbfodrlAcsaFrpP1LiB0RoLY3VfsMVlZWaO6KwyvIci3Qe4Sazbwp2g/jLvsB9HdOv8AwQsSxg4fZ0+Bf8oUvZadnT2SfQU1zoZpjAvp9DA5PRD5GLAXhJn3k3VfcEBZ2og9AXqG5aexb4MNWCM5qcmejWcupKwzyLyVXNg7lGLWe591J3K7wYRKM/ErDuQqHl/Ia3i3Itbv7u6Qj5PrguXF/1to9uL3/0/SC6ODcwrWMQ5+E+tBYPMLzHHMZ69b0HA5Ju7DY3Us/hU58Pe8H5hTZTatT0DvZVh7XaQHb1qvY96Bw6wnGhz8ROkd4g+bxCKnNUYL64kGPStkA1j/78idAgt5hlNxPHsJJAU9W9FzGht9gvnN8DDm8x9fIkCvzRilrPcp0fhv+EbWexuz0cdYT5IkSRIXvwAeq3Gl09AqeAAAAABJRU5ErkJggg==>

[image22]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAGMAAAAbCAYAAABoSjE5AAAD0klEQVR4Xu1XW4iNURRe7onciyHlbiSXhkwelHF5IJIXaZoG4UlKmXmiJLklDx5GKVEepIk8CSWXEoY9jImkUSJhisYYTcPcfGvO2uyz/n3O+edyktP+avXv9e219l57rf3/e/9EAQEBAQEBAf8fDNFIyG1IJ0s10d0nROdYoF+E3LB92jcV4Lu5O/a5BuRwK3Jw+BHReLTnQC4jH2XazovHRAsl4R11REN0PwYr705yXxANhn09ZJzuy3U8JVqJdbe5HBLXj3OLAq1yeS+QvOFSjKRBXKBvr+bS4RnRFPjUcSC6L5eBNTf6Ni5z/NXRfARxitET8JjYDas1n8vAmt+mKgbkpOYjyFQM8Ec1FwfwewdpVVwB5KPslPl4vpS5O6uIZonNe8uxresv/b/guwefhKVo34c02j55I3dbf9jNQGb6o90KaeFvuDtWX6OGaBLmaZK5Lxg5k9Fepm29SFcMLG6m6WEx8Fbs43GtLoGW2URxkJBikWbYX+F+PEsh09D+7vozxP+ao09nG16Dsku6dJhEMYpcGw3JAxcyrSC27drXBc9j54e8gf0lbZMSTjHazd/kFPPuw/Oq6WExGPCtRDAbFJeUKOG6FsC73XLwW8Mc727LoV0CWW91BmxaIDtc7gHRGHCfMMY92B+oJBrg9vtQSzQaPhUx5Jj21YDNTcgPjp8l9tmZ7s1gmN4VowgJua64SDFQhAXMucWAPk9sC1xbC9hOlLevnTeO7udNIP5Nui+bkLirZUN0SAyntZ0X2SwGg5OF82Cqo0eKwecFc24xcOWeyxySusS1ZSD5K+Szxm/UT18xGDJXg+azBcQ8GfN95X8M1hHjWiM3rFQxJiFTMXoLjNsMqXf0SDHkbMpYDOiFkBrYj3I4PpgjC5UCn5X5tuh+DSRwBOz2ZxLfXBYcC8/n4SNr9iJuMdB/XnNxwH5uIL7A4hTjDtFA6F+MOh84ATpBYlvFZwWeDyEN/FlzbTRkV3fFlkE+a18La+Ph23x8BE4Q7b4/cD7YkJBb6M/TfXEB32p7rfQFjL5FzOG5zuH46vunQNA3sY5Yzjg2u2S8g5ZjQG+B32JHj8yZDWCOSt88Mn+t5iPAgkpssJATJnEA5WPRyyUBH3wTdAcYZyfGOMVtX2IwV6nwRywHn43M4VnOOtp5Ru7wkCrIa5O46nbtfNgdZztsrgnQK+w44vtN/Apdvq/Bn0/M8QqxbLPcc6JhEne+a5sT4EVBBrkcL9jV/zU4Pmyw2fx241Y1VPcH5BpQ8UMm8SOYVnCTGat9AwICAgICAgICArKH3+RJNOduwh5IAAAAAElFTkSuQmCC>

[image23]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAGMAAAAdCAYAAAC+E9IkAAABwElEQVR4Xu2YO0sDQRSF1wfiA0QsDCabB7uLYEBQsBIsUohYCBb+AtNqIxYiiL9AxM7GWkW0srOwUER7CwUbKwUNiCgKKusZucHkEmTdxBTJ+eCwM3N27sC9uzuTWBYhhBBCCCGEEBKUZDK5C81GIpEO7ZEqg0L0Qq9QznXdHu2TACQSiTFoDnLyY0joKvpraDYU3BoYzF+G7qEtaEj7pARIVBZ6F/m2bbelUqkdtC+gE+gUtzXreUGIRqPtmH9j4kIZ7RMFkpRLp9MtKMC6JO0FBRlAf1D6fjweH9Xz/griTeFNO0e8SyirfWJ9F2NTrseS/Hnpz0j/Ft3GokllgHiH+XW40ReAhPRDE9I2G6+fT5DneZ14kjccx+krnlU+eNOGsdYn9IA3pkv7dY88rb4e/0caUexpWfdMm3VNNYth9iisdWXWQ0EmrZAntpoESRmRYhxor1LgUNCNxK9gjQ9ct7VPBCRoSYqxoL1KEIvFbMR+ht5QFE/75IcmJOkJejRtbYZFNuk96A6b9KL2SQkKfk/say8siJWRmNeI36p98gvm7xA9FgZzFEYBjlCAce2RKoNPk6vHCCGEEEJqli9mT2cn1D7YbwAAAABJRU5ErkJggg==>

[image24]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAALYAAAAdCAYAAAAHK5YpAAAFTElEQVR4Xu2baWhcVRTH01jFHVxiaJa5k0k0Nipao2ihCNVKUanULy5FUFFUBHGrBT+IWGvVL4IILiB1K35QqIK10S+1oraKS5VKVepCW/BDUFMC1pjQ1t/JnJu8nmRmMpsZZ84PDnPv+b9737vnnnnvvvdmmpocx3Ecx3Ecx3EcpxS6urrODSEswM5XW6C++ZlM5oyOjo5jbBvHqXWaSeBDBewfbDM2zzZ2nJonJrL19/f3H5lOp+/MpTu1g8wVc7TT50lpa2s7tVDiRt3P3LUJJ5/7mJu9qVTqAz4XW70hIRBPa9Lutlokkdj3W62eIWGWMuYBvvzHWm224djSHNtf2Aj3Qj1Wb3gIzFeStHzbX7ZaJJHYl1qtHtEl2E065q1Wn204pvXYGMf4VPCr6FRI5mUxadvb2zusLrDNC7rNfqvVG4x1LeMcwt6Qp0NWnyFzJGbYjdFBf1dhz+E7K7lhEUifca5+IaGPths4CcLkMmSX1QRdux3EfiewS6xeL3R2dnYzvucZ59+SgFYvBvp5hT62SVyJ30Xd3d2dlEexreKTpLdtCjCXdt/pPK2gfoTdwDEQqAMasN3Yxxr87ToR4n+NSb/AtqsXGN+AjJNkW9XT03Oi1YuFvrZgm7T8pcZw/KTBPm7X+ujhrXKj2++0fqcAGjg5szwTsmfvZym/GP0sT06xbeoBvqxXh+yX+CfGe4fVS0VjeXNfX99RlEc0jgtFSyzpBmy7XLDtr9rnUqs5eYgJPI3/1pA9m3/PHXe7kZtJjAurHWz2ezLr3Es4hmusVgZzZe2r497eVOHLOn2O0v9JfC7UfXwWNcbSS301V4aWZJsCVPV46xLWfqdpwKYktoB/jerbcmnWX4hib3rYx5+l7CcXIXu/MFyJZUc+2McmOW6ScpHVyoE+N+oYVvb29p5gdadp/NJ4rSbutImDf53qg9NoV+Zqlwu5PMvZzPrzwT6+LXY/+WD/fXy5XqXPfZTXWr1S0P+wHLeM2WrlwtXybPoew4bk5GT1hofA7JLgy9MAq8nyQ5Na9I+sju/yYhNOnhaUkNhfF7ufmaJXLHm0N8Z4z7F6OcTYWX+l4Uv6KPv5A1svCW/1hiOTyaRi8AnOdVZPT76ckMR+x+r4ltiJoz4Pexi7K+lXbTV2UB5/YWe2trYel9Tp7zL0NXJTlzwLBX2yIGVpRwKePtmqfORyTv8r5diwd61eKjF21l8NJJbEb0+Mr9UbCoKwQYP/g9UEAnVPnBy5dEc/9R2qH5bYlN8y9RHsk1hX35A9Y+tZczC+HKL8jennCz2O+VLnWO5N6hWmmeP7XMd8Q1OJN2r00S998Pm+1aqNPu351PrrHgb9Ova2JovYfpkAWSYkb0bktwdB14lBbx5lsrHlUraJTX0R9Y2xTvnDpK6+KYkdssczsZ1cPahvSOjjiZ3QL7b9Vhr6X6zj/jld5M2uwBjv1vYPWM2pEZicFUzuk9ibkszRbxNb0KTbh/2G/Wj1MH1iSwLkTNRgEjtk/xSRc/tKE7LP9oeL+RGUbEubLut3/gfYxCapH6J+IL6lDGZpor6h+MIn/g5jBok9scYW2M95+bavBv5YrYEgua5IJpgm6MSrX8o7xMcXYBX2iPj43JNYS6/TzwdtosoaNZaDedwX/uMz9mxDLJ4oxWw/zsyQv5TJkwS5yUrLXXnIPjZLJuCg1LGXsNvU91hKf/FGs+vls6Wl5Xj872GPU50jL04obxZNy/IblkOc4Vtlv7S7Reu91X7JUgsw1r2lmO3HKRN51Z4v4WQpkuuVsiSr9TmO4ziOUy/8C+ap2C6GppXBAAAAAElFTkSuQmCC>

[image25]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAF4AAAAdCAYAAAAjHtusAAAB10lEQVR4Xu2YzysEYRjHp82vlNyobWdmd3YyWSk1pRyUxAE3JwclNzenTdxFcRF/gDhwV+QkJweHvSnKSclJu+RHqPV9eLbsE8vanQPzfOrbO/N+3/ed+r7Pzo81DEVRFEVRFEX5u9i23Q/loXPpKcEQQdjHFHo8Hp/wfb9WDlCqhOd5TQg6zRW+J30lABKJRCvCzkIvqPAu6YcWy7IGoOlYLOYW+hDSEkJawWHkw9AfQwFjjS0oh+NF6YcehDKJcJ6hJ77nNqDdhE6wGYdoM9Qn55UC4/v4lnLlOE6z9BXjrbKvXdetR7vMYT0icB+BtfE5aVjO+wyMW4VuMH9ceooAIa1Ti8AOKGRU6yydox3j0LOpVKquaNIXYGwPr3FGmyl9hUFI7dAIH99RaIVbQzQabcT5Gjamo3hWaUzT7MW8XegSSktfEXB152V/JWDTHKz5AN3jzcaWvmIEEzyRTCZbsO68/f4A35B+qEE1dlPoqNB96VUTelbgOqe8yUPSDx0IfIbDmJNeANDfBaN8vQydywFhgYLIQbc4rpFm0GDTt+lXIPv/Pfha7eTq25GeEjCoukHZpyjKd9DbEX49C+UKX7pTci2lDPjt6OIXOpJrKYqiKBXxCvkdh4cuYRPCAAAAAElFTkSuQmCC>

[image26]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAACsAAAAdCAYAAAAzfpVwAAACZElEQVR4Xu2WPWgUQRiGL/FQxD8UjivuZ+6Og4NDKztBbWIhaUIEsY+CxVkKIvgDVkJAq5AqoBIEiSkEsZCENGIRq4QQERuLs1KLqPj/8wyZPec+dy87c3t4YF542Zn3++bbd2dnZyeV2sR/hmKxeFkpNQUP0R2Q8b4A5kbhd6u/Cn/ZOYmjUCjsl1ocYGxcm6tWq7tN/35PzfIKz5XL5azUHZAOGhj9saHZUqk0IrW4oPgzqflCG4UTtpZmNk7CSQKLJqHz00SAh7zO2A9SdwXL6DB1TlDvBb6OtQKZTGanMfgePunC7CDjmvCODPiCWnMdvfia1Sbha5pbZCwumMmj1GgEfWZ1yPi5ZOe10IXZj3Bc6i5g/Df73rSHjZ8xO68FX7PMypLUAjBDV+CNer2+1fT3co8G1zP5fH5fkId2G65a/ZWOXnzM5nK5PGPOS12jVqvtIvbScNn01+A7+BZ+sdLT9GfgtH44rp+ZhKtWvB0+ZslfkZpGpVLZo8zuoPdeWVv2neFagBk4GJWPfhr+NO3jpvYrEx5wvddfcC3Aa7qpIvZWYveIPdVtrtd0XbQLVvwBPPVnhCNczercto07BPzrt5H3Cb5JJXmK8jDb5DIodRus1yOm7oyMdQUXs+SNsfUckLoEefO6pu9pLBKOZhekFga1vgR0zeSWgEZcs+RcVNZBuRPi1owFtX7ovQsfB4XhczjL13qL/bIYMkaf4h9JPQyJmvUBN19jvW6Xehh44JHg9P8voH+LU1LsS2B0OpX0x9ILZLPZHSrij9V3wOhDZX6hfQ+MfuWDOSv1TVj4DQgUwK5iD0XzAAAAAElFTkSuQmCC>

[image27]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAEkAAAAdCAYAAADmbEE9AAAE4UlEQVR4Xu2YWYhcRRSGOzHuoIji6Cx9exaFDKLo+CD4EtEXjQoBY9zQoOKTCy6ISxQUJca44EMUE1c05CUhKBr1QUkQF9SHiC+iRDSOCKImTjSOjNPxO911xuq/q3p6MAMT7A8OXXXOX6eq7q1bdW+XSh06dOjwP6Ovr++UoihWq3+uUqlUVqlvOuYxwduxLdhu7MdyuXxJV1fXkSpMMTg4eDxtPhseHj5EY05/f3/XTE3zDQ0NHYX/NPo6I9jp2ImxxuGmdQ8MDJyMvgjlspUjyXzajlm+yJeGi3ET4p+wXdh67D7sDWwf9ofqFZsIuvfJM6CxmJBvRkbOOyXH46rBfo81Dm3fSWirXKyjXUP9B2w0btcAwUexCZbds6kVEyZvK8sGe7/GndD5N+rPEQ34O405xNaEfs/TmBFurOfZh2u+agL2hHzOHC/XgEP8I+w69ZdGRkYOjjrIwjIdDLo9GnPCZG5RfwZb4rV+afOiBp3e3t7D0Uzwe5LGDGKbsFHPxTgvVo1DPzvVF0N8aaE3jKt6d0i+wwbTEEzgA1G/gX8d9rT6c6C9zfP19PT0ajwGzQb1OdaeeSy3C+35sIWqsxWUG3tMkwbHuDlzS1mJBtGwQTLJY/HtZSDLYn8r0L5uufj9KhFbFNcZ39txPcZy2EZc1DdvH98a1ZHjGfx/qV+x9lMVGt3sSSNNS1xP26vF/8JM8vBInOm5uCCXxTHb9DUX9cVxPcL2mee8QttLc3MKfT2gfgXdx14+iMrPIWF+Rxd8ANg54v8iNbAcaO/wXAz8hDhG/bV2c3Fkn8qFuSpyLfC8lOdFfr9Ii2JfCnRPeOFhT4YtEV0Ou7A+gAZy/hxox6L+U7ZJ26RAtznhGw853hT/u3E9B7orvLA9JJrkThwjuiToRnwSGsv5c7gee9BOI36XYNdja81vx7q2SWCn46/qpO1LIXeVw2jIfPYCSX2FalOgO98LPsivRZOFzld6O43l/Dlcbxt+KmafNepXivobdlOfRbSBM+Yng+9KymerNgWP5Fm1gicp2lzWdHChtyHJrRr3mPpTTPdehn+91H/xycaE0zF5k4kti/vgd4dqctj7YK1Ao7/DhF8WTRK0n5qewe7km+nQRDw7acXuaCs98eG4XtQfm6YXSfy/YevUH5jawJljJddXCjt5a4Wi/pZqSb4UTRP2cdlqUsZ08Rh07wX9do0paO7JvUFbDj6m+9TvFP9u4GZjGs/BTVpaK9DoWk+gdy7GVg2aD4N2i8Ydz6V+hZt6GLo/TUv5KY3HoFmIjZcy32LEvlVfTLSBmzWcdK2g3Q1TFV+GWDXSTGF3KcQnS/LOoaDZbFr1K3S5yvvs7u4+TuOG/YWB7pGg26tx+wAP+9FWqgs0HoPmA8tjJ7PGcqB/Sx3+QrmCQR8R+R/D9jCYT+jg3LhNCrQ3Wh77j0djBrHni/ojXg39TYaJvmr7Ir+vYBvLzX9prPUc9j9VWB21lRhslPbLo64aqNQ38F2lzGpMgX63+mqQ7BqCq7GN2EPtHMEK7b6vtPHaP9exi6++/QYX6K6ifiS3fdfmIrN6kQzrgEdim/oPFBj/Bsa/Uv37FXuPmvU7MUvYgQET5TY/0/4TdLS4iP6+OFBgzFUu0EXqnzXCYxf/hTGnYbwXYPeqv0ML/gFgi908B+xCWQAAAABJRU5ErkJggg==>

[image28]: <data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABcAAAAhCAYAAAAyCTAQAAABlUlEQVR4Xu2Uq0tEQRTG12UFk0HBct+PtrYV0WSyCILFaLHbNIig3SKif4DJYBJENBjMhu0Go8FFfKwaFF39Ds7A4bvOrtiE+4PD7HznO2ceO9xKpaTkzwRBMBpF0aeOMAw32CfEcbzKXgn0GGOvpU8WQOGEKriGXmMjqGLhJeRvEe/4vZWmacimAjDOI6ZR9GgWOGePBb5DDFXWnaDZLoYaxh17AjSps09A7oY1J57nDaOgY+e2OaKtfSa3KDnWneC+53SBal5ogtPsQX9g3QnMTRSdqvmabY6Fp8gr+rLWugLzhzwzO8+ybATaq2l+QN6uT68ACl4ajUY/aZN29/rdY36sfT1BwRlrAvSmWUDevZwowO8V9jnJ83wQO1tnXYjMy5CQOXwLSZKMs88JCjdxrwOsW9TV1DFecb4raHzBmgYNO2aBI3uCX4HdzPYqQH7G7h7xxHkn2PW27Ix1oirXYZqfcLKAmBAttSN5Ffvss/i+PyQ++XJyrgCMz4g24g5xj3hDXLJPE33/mT99hktKSv4FXzQ9hYRrlD2gAAAAAElFTkSuQmCC>