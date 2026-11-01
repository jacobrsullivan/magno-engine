# magno-engine — deep dive and open-source readiness

**Date:** 2026-10-31. **Repo:** `jacobrsullivan/magno-engine` (private, 4 commits, clean
history, Apache-2.0 + NOTICE, SPDX headers on every source file).
**Intent:** open-source once the engine is useful to game builders, not only to MagnetoCore.

## 1. What is actually here

MagnetoForce is ~3,350 lines of C++ plus ~1,950 lines of GDScript fixtures:

| Part | Lines | Role |
|---|---|---|
| `magnetoforce/include` + `src/` | ~880 | Pure field core: `MagnetoStep()`, params loader, LUT loader. No Godot types |
| `magnetoforce/gdextension/` | ~1,100 | `MagnetoField` node: broadphase mirror, apply loop, latch execution, compound/constraint attachment |
| `magnetoforce/tests/` + `tools/` | ~1,350 | 4 headless suites (~800k checks), fitter, emitter bench, Magpylib bake + twin check |
| `game/` | ~1,950 | 10 self-driving verification scenes and a device-suite runner. **No playable scene** |
| `docs/` | 17 files | Requirements, architecture, 6 subsystem specs, perf protocol, risks, runbook, decision record |

The design holds together: evaluation is a pure function over struct-of-arrays, application
is a flat server-direct loop, latch/break is decided in the core and executed by the host,
and the emitter cap, clamps and radius floor are enforced in the core rather than the host.

## 2. Verified in this session (desktop, M-series Mac)

| Check | Result |
|---|---|
| `make clean && make test` from scratch | **PASS** — 89 + 800,327 + 21 + 20 checks, 8.5 s wall |
| `godot --headless --path game res://scenes/phase2_modules.tscn` | **PASS (macOS)** — plate latches, ring never attracted, magnets attract/repel by orientation, 8 active / 3 culled |
| `godot --headless --path game res://scenes/gate_0d.tscn` (Phase 0 criterion 1) | **PASS (macOS)** — physics p95 3.33 ms, MagnetoForce p95 53 µs, 40/40 latched, PR-5 5a–5e clean, 5c at 41% |
| Device evidence (from `notes/measurements/`) | A16 release build: 64 bodies at **2.92 ms of 6 ms**, 20-min soak flat, 0/3600 over budget per bucket |

The desktop GDExtension loaded from the pre-built dylib in `game/addons/magnetoforce/bin/`
(ignored by git, so a fresh clone must build it first).

## 3. Strengths worth preserving

- **Pure-core boundary.** Headless tests cover direction, polarity, falloff continuity,
  clamps, latch state machine, emitter cap, modulation, and the LUT refusal path. This is
  the asset that makes the engine portable to another host or another game.
- **Refusal over fallback.** Unknown param keys, bad LUTs, and an unreadable sheet all
  fail loudly, and the suite runner refuses to record numbers from a fallback run.
- **Measurement discipline.** Release build, on device, p95, post-soak, with the
  instrumentation contamination (I-73) found and fixed. Few hobby engines have this.
- **Clean history.** Secrets guard in place, UDIDs abbreviated, activity log purged from
  history rather than merely deleted.

## 4. Gaps between "works for MagnetoCore" and "useful to game builders"

Ranked by how much they block a stranger from using it in their own game.

1. **No playable example.** Every scene is self-driving; nothing reads `Input`. A game
   builder cannot see the toy without writing their own scene. A single demo scene with
   touch/keyboard control, a visible core, and a handful of bodies is the highest-value
   addition.
2. **Latched bodies become invisible.** `attach_compound()` calls `set_visible(false)` on
   the absorbed body and only `carry_absorbed_bodies()` moves it. That is fixture-grade:
   in a game the mesh must stay visible and ride the core. One-line fix, but it changes
   what a demo looks like.
3. **Game-specific scale is baked in and CI-enforced.** `test_clamp_regression` asserts
   `r_core == 0.5` (PARAM-12) and `R_field == R_latch + field_reach`. Any builder whose
   world is not 1 m-radius cores fails `make test` on first retune. Either make the
   invariant a *relationship* (mass-ratio check) or move it to a MagnetoCore-only test.
4. **Authoring is stringly-typed node metadata.** Bodies are tagged with
   `magneto_material`, `magneto_volume`, `magneto_radius`, `magneto_moment`,
   `magneto_moment_axis`, `magneto_emitter`, `magneto_emitter_axis` via `set_meta`. No
   inspector surface, no typos caught, and **an untagged RigidBody3D defaults to Ferro**
   (`magneto_field.cpp:308`), so dropping `MagnetoField` into an existing scene pulls every
   rigid body in range. Default should be Inert, and the tags should be a `MagnetoBody`
   node or a `Resource` with exported properties.
5. **Platform coverage is macOS + iOS only.** `magnetoforce.gdextension` lists no
   `android`, `linux`, `windows` or `web` entries, Android is a declared launch platform
   (A-2), and nothing but macOS/iOS has ever been built. `M_PI` without
   `_USE_MATH_DEFINES` will also fail on MSVC. No prebuilt binaries are shipped.
6. **One core, one field.** `MagnetoField` assumes a single player-driven source;
   emitters exist only as latched modules. Two fields in a level, or an environmental
   magnet, is not expressible. Fine for v1, but say so in the README.
7. **Debug overlay is still a data surface only** (PR-12 / R-4). Builders tuning feel
   need to see force vectors and latch state; the getters exist, the drawing does not.
8. **Long-session leaks in the wrapper.** `latch_state_` / `latch_dwell_` are keyed by
   instance id and never erased, so a game that spawns and frees thousands of bodies
   grows them unboundedly. A body freed by game code while Latched leaves its shape on the
   core forever (no break event fires). Both are edge cases a real game hits.
9. **No versioning.** No tag, no `CHANGELOG`, no stated API stability, and
   `compatibility_minimum = "4.5"` while everything was built on 4.7.2.

## 5. Open-source hygiene before flipping to public

> **Hygiene pass applied 2026-10-31 (uncommitted at time of writing):** placeholders for
> host, IP, user paths and Team ID; the stale status lines below rewritten; the
> editor-import step added to CONTRIBUTING; the "append to activity_log" instruction
> replaced; `.github/workflows/test.yml` added running `make test` on Ubuntu and macOS.
> The lists are kept as the record of what was changed. Still open from this section:
> `.clang-format`/`.editorconfig`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, templates, topics,
> and a release tag.

**Personal infrastructure leaks** (all in tracked files; the secrets hook does not catch them):

| File | What |
|---|---|
| `docs/device-runbook.md` | `bobs-mac-mini`, tailnet IP `100.126.167.106`, `/Users/bob/...` paths, Apple Team ID `K5S394CGBZ`, references to `~/Desktop/operations/fleet/ios-devices.md`, `ssh -t bobs-mac-mini` commands |
| `docs/performance.md` §2a | `bobs-mac-mini`, Tailscale, abbreviated UDID prefixes |
| `notes/roadmap.md` | `bobs-mac-mini`, Tailscale, a `sudo xcode-select` command for the mini |
| `magnetoforce/SConstruct` | two `bobs-mac-mini` comments |
| `scripts/check-secrets.sh` | `operations/fleet/ios-devices.md` reference |

None is a secret, but all of it is somebody's home network and should be replaced with
`<build-host>` / `<team-id>` placeholders. The Team ID is semi-public (it ships in every
IPA) but there is no reason to publish it gratuitously.

**Stale status text that contradicts the measurements** (a reader hits these before the
good parts):

- `docs/README.md:15` — "Nothing has run on a phone yet"; Phase 0 status block still says
  the device is missing and R-1 is the only critical open risk.
- `README.md:99` — "3 suites" (there are four; the README says "four suites" 30 lines later).
- `magnetoforce/README.md` — "three test binaries", "Ferromagnetic and inert materials
  only", "Known gaps" list that Phase 1–3 closed.
- `game/README.md` — "Neither has run on the pinned iOS device".
- `docs/implementation-plan.md` header — device run described as still outstanding.
- `notes/roadmap.md` §Next — says Xcode is missing on every machine, two paragraphs after
  saying it is installed.
- `docs/device-runbook.md` status line — "nothing has run on a phone yet" above sections
  that record the runs.

**Process artefacts a public reader cannot resolve.** 217 `I-nn` citations across tracked
files point at the withheld `activity_log.md`. The README explains this honestly, but
`CLAUDE.md` and `CONTRIBUTING.md` still tell contributors to *append to* a file they
cannot see. Either publish a redacted log, or strip the instruction and keep the citations.

**Missing standard files:** no CI (`.github/` absent, though TWIN-8/TWIN-9/PARAM-10 all
*require* the clamp regression to run in CI), no `.clang-format`/`.editorconfig`, no
`CODE_OF_CONDUCT.md`, `SECURITY.md`, issue/PR templates, repo topics, or release tags.
A GitHub Actions job running `make test` on ubuntu and macos is a ten-line file and
would also prove the Linux build for the first time.

**Bootstrap trap not in CONTRIBUTING.** `magnetoforce/README.md` records that Godot only
loads extensions listed in `.godot/extension_list.cfg`, which only an editor import writes
(`godot --headless --editor --quit --path game`). `CONTRIBUTING.md`'s bootstrap omits that
step, so a fresh clone's first scene run will abort with "MagnetoField does not exist".

## 6. Code observations (none blocking)

- The docs call the hot loop a "tight SIMD loop". It is scalar double-precision with six
  `FieldAt` samples per body for the central-difference gradient. Measured cost is fine
  (129 µs p95 at 64 bodies on A16) so this is a wording fix, not a performance one.
- `Out::suppressed` / `clamped` are `bool*` fed from `uint8_t` vectors via
  `reinterpret_cast`. Works on every ABI Godot targets; cleaner to make the API `uint8_t*`.
- `R_near` is loaded, documented, and never used by the solver (the dipole band was
  deliberately not built, FS-7c). Mark it reserved or drop it from the sheet.
- An absorbed permanent magnet is re-injected as `Material::Ferro` with the reference
  volume (`attach_compound`, `a.mat = Ferro`), so its break predicate runs on ferro
  numbers. Harmless today because break depends on field fraction and impulse, not material.
- `set_attach_mode()` mid-run with bodies already latched mixes bookkeeping (joints vs
  absorbed shapes). Guard it or document "set before `_ready`".
- Every `godot_cpp` include in `magneto_field.h` is fine, but `ios_sdl_shim.cpp` is a
  workaround for a Godot 4.7.2 template bug and should be fenced with the Godot version
  it targets so it is deleted when upstream fixes it.

## 7. Suggested order to a public v0.1

> **Update 2026-11-01:** Items 1–4 below are now implemented and verified:
> - **Core & Wrapper Fixes:** `core_rid_` excluded from broadphase query + multi-shape collider deduplication; child-of-`Core` auto-resolution; absorbed compound bodies stay visible (`set_visible(false)` removed); freed bodies cleaned up from `compound_order_`, `absorbed_state_`, `joints_`, `latch_state_`, and `latch_dwell_`; mid-run `set_attach_mode()` guarded; per-shape external contact impulse attribution in `ATTACH_COMPOUND`; polarity-reversal break on latched `PermanentMagnet`s (`PR-7` / `ATT-7`); `ModulatedMoment` used in `StepLatch`; baked `Lut` wired into `FieldAt()` (`Core::lut` + `LoadLutFromBytes` + `MagnetoField.lut_path`).
> - **Typed Authoring & Parameter Flexibility:** untagged `RigidBody3D`s default to `Inert`; `contact_monitor` auto-enabled on magnetic bodies; `MagnetoBody` child node added with Inspector properties and automatic shape volume/half-extent inference; `mf::FitParams(Params&)` added and `test_clamp_regression` relaxed so retuning `r_core` works cleanly.
> - **Playable Demo, 3D Debug Overlay & Multi-Platform:** built-in 3D `ImmediateMesh` debug overlay (`debug_draw_enabled`); interactive `game/scenes/demo_playground.tscn` with keyboard/mouse controls, SI/game unit HUD toggle, and headless self-test; `M_PI` replaced with `kPi`; `ios_sdl_shim.cpp` fenced to Godot 4.x; `linux`/`windows`/`android` library entries added to `magnetoforce.gdextension`; Linux GDExtension build added to `.github/workflows/test.yml`.
> - **v0.2 Pairwise Magnetism, Environmental Emitters & Prebuilt Addon Packaging:** budgeted peer-to-peer permanent-magnet interactions in `MagnetoStep()` (`pairwise_max = 16`, `pairwise_gain = 0.35`, zero hot-loop allocations, translation-invariant mutual force/torque even when the player core is off); standalone environmental emitters on `StaticBody3D`/`AnimatableBody3D`/flagged `RigidBody3D` via `MagnetoBody`; `.github/workflows/release.yml` cross-platform matrix (macOS, Linux, Windows, Android) and `scripts/package-addon.sh` for building and packaging `dist/magnetoforce-addon-v0.2.0.zip`.

1. **Hygiene pass (half a day):** placeholders for host/IP/paths/Team ID, fix the seven
   stale status lines, add the editor-import step to CONTRIBUTING, drop the
   "append to activity_log" instruction, add CI running `make test` on macOS + Linux.
2. **Builder-facing fixes (1–2 days):** default untagged bodies to Inert; keep absorbed
   bodies visible; erase latch state for bodies that leave the field; handle a latched
   node being freed. Relax or scope the `r_core == 0.5` CI assertion.
3. **A demo scene (1–2 days):** one playable scene with input, HUD, a visible clump, and
   the five materials, plus a short "Using MagnetoField in your project" page that
   explains the seven metadata tags (or the new `MagnetoBody` node).
4. **Platforms (1–3 days):** add `linux`/`windows`/`android` entries, build at least
   Linux in CI, fix `M_PI` for MSVC, attach prebuilt binaries to a `v0.1.0` release.
5. **Then flip public**, enable GitHub secret scanning and push protection, keep the local
   hook, add topics (`godot`, `gdextension`, `physics`, `jolt`, `magnetism`).

What stays MagnetoCore-specific and is fine to leave: the parameter sheet values, the
Phase/PERF gate framing in the docs, the measurement logs, and the single-core assumption,
as long as the README says which parts are the game's tuning and which are the engine.
