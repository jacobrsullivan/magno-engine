# Contributing to magno-engine

MagnetoForce is the physics runtime for **MagnetoCore**: a C++ GDExtension that evaluates
a player-driven electromagnetic field model and injects force and torque per physics
tick, on top of Godot 4 and Jolt.

Read [README.md](README.md) for the shape of the thing and
[docs/README.md](docs/README.md) for the governing documents. **The documents win over
the proposal**, and code cites their requirement IDs.

## Bootstrap

Two directories are fetched rather than committed, which is why a fresh clone cannot
build until you run these. Both are gitignored.

**1. godot-cpp.** Pinned to branch `4.5`, which is what the extension declares as
`compatibility_minimum`:

```bash
git clone --branch 4.5 https://github.com/godotengine/godot-cpp.git .godot-cpp
```

The tree this was developed against is commit `60b5a4196de8442b43b32ba68ebe1e79cfcb762f`
(2026-03-03). If a later `4.5` commit breaks the build, check out that one before
assuming the breakage is ours.

**2. A build environment** holding SCons. A venv is used so SCons does not have to be on
the system PATH:

```bash
python3 -m venv .buildenv
```

```bash
.buildenv/bin/pip install 'SCons==4.11.0'
```

**3. Godot 4.7.2** — the editor/runtime binary. The project is built and measured against
`4.7.2.stable.official`; the version string is printed by every scene, and a mismatch
shows up in the logs.

**4. Optional, for the offline digital twin only:**

```bash
.buildenv/bin/pip install -r magnetoforce/tools/requirements.txt
```

Magpylib and NumPy are authoring-side. They must never become a runtime dependency.

## Build and test

**The headless core needs no Godot and no device.** This is the fastest loop and where
most of the physics is actually verified — four suites, ~800,000 checks:

```bash
cd magnetoforce && make test
```

**The GDExtension for desktop**, which lands in `game/addons/magnetoforce/bin/`:

```bash
.buildenv/bin/scons -C magnetoforce platform=macos target=template_debug -j8
```

SConstruct also copies `magnetoforce/params/default.params` and `magnetoforce/params/hero_cylinder.lut` into the addon as **build outputs**. Do not commit those copies and do not hand-edit them: the canonical files are the ones under `magnetoforce/params/`, and duplicate copies drift silently (`activity_log.md` I-65).

**Register the extension once per clone.** Godot only loads extensions listed in
`game/.godot/extension_list.cfg`, and only an *editor* import writes that file. Skip
this and the first scene aborts with `MagnetoField` missing (I-15):

```bash
godot --headless --editor --quit --path game
```

**Run the interactive playground or any verification scene** (each prints its own pass/fail verdict in `--headless` mode):

```bash
godot --path game res://scenes/demo_playground.tscn          # interactive window
godot --headless --path game res://scenes/demo_playground.tscn # automated self-test
godot --headless --path game res://scenes/phase2_modules.tscn
```

**iOS** is a longer story with six packaging traps, every one of which fails with exit
code 0. Follow [docs/device-runbook.md](docs/device-runbook.md) rather than improvising,
and copy `game/export_presets.cfg.template` to `game/export_presets.cfg` with your own
Apple Team ID.

## House rules

**Enable the pre-commit hook once per clone:**

```bash
git config core.hooksPath scripts/git-hooks
```

It blocks credentials and personal device UDIDs. GitHub's own secret scanning is free for
public repositories but unavailable on a private personal one, and git history is
permanent — a secret committed today survives any later redaction.

**Every new source file gets an SPDX header**, two lines, `//` for C++ and `#` for
GDScript, Python, SConstruct and Makefiles:

```
// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
```

A file lifted out of an Apache-2.0 repository with no header loses its licence, and
engine code gets lifted.

**Cite requirement IDs** in commits and comments — `PR-5`, `FS-3`, `ATT-9`, `PERF-11`,
`MAT-4b`, `R-1`. If a change contradicts a governing document, update that document in
the same change or say explicitly why not.

**Record what you measured, including the things that turned out to be wrong.** Several
rules in this project were falsified by measurement, and a finding recording a dead end
is worth as much as one recording a fix. Put the reasoning in the governing document it
affects, or in a decision record under `docs/decisions/`, in the same change.

> The `I-` numbers cited across the docs and code comments refer to `activity_log.md`, the
> maintainer's engineering log, which is **kept local and not published** (gitignored, and
> removed from git history rather than merely from HEAD). They are provenance markers, not
> broken links: wherever the reasoning is load-bearing it is summarised in place, and
> nothing you need in order to build or test lives only there. Contributors are not
> expected to have or extend it.

**Update [notes/roadmap.md](notes/roadmap.md)** when the active focus moves.

## Measurement discipline

Performance is a gate, not an aspiration: MagnetoForce ≤ 1 ms, solver ≤ 5 ms, of a
16.7 ms frame, with ≥ 64 active bodies. Before quoting a number, read
[docs/performance.md](docs/performance.md) §2 — it is short, and the protocol has teeth:

- **On device, release build, post-soak, and report p95.** Desktop numbers are
  directional only and say so in the output.
- **Do not measure on a machine that is simultaneously building.** One desktop run
  reported p95 8.3 ms against a 2.7 ms baseline purely from host load (I-68).
- **Never print from inside `_physics_process`** in a fixture. On device `print()` is a
  flash write, and inside the measured tick it lands in `TIME_PHYSICS_PROCESS` — six such
  prints cost one scene a 17.9 ms max and 60 breaching samples out of 3600 (I-73, I-77).
  Queue the line and flush it from `_process`.
- **Verify artifacts, not exit codes.** The iOS pipeline has produced a clean exit and a
  working app with no engine in it, no parameter sheet in it, and a stale `.pck`. Grep the
  `.pck` and the built binary for what is supposed to be inside them.
- **MagnetoForce timing carries ~2× run-to-run variance on device** from scheduling alone
  (I-78), so a result anywhere near the budget needs repeat runs.

## Scope

**Not being built here:** a rigid-body engine, a Maxwell solver, eddy-current FEM,
hysteresis, soft bodies, fluids, or lockstep netcode. If a task starts to look like one
of those, stop and flag it.

**Never ships on device:** Python, Magpylib, Chrono, MuJoCo, Genesis.

A few deliberate oddities will look like bugs and are not — non-physical falloff, the
two-pole model as the primary path, conductive drag without a leading minus, soft iron
not reversing under reversed polarity. [CLAUDE.md](CLAUDE.md) lists them under "Things
that will trip you up". Read it before fixing one.

## Licence

Apache-2.0. By contributing you agree your contributions are licensed under it. See
[LICENSE](LICENSE) and [NOTICE](NOTICE) — note that godot-cpp, Godot and Jolt are MIT and
are linked **statically** on iOS, so their attribution travels into any shipped binary.
