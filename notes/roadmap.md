# magno-engine roadmap

## Active Development

**Current Activity:** **20-minute soak run on the A16 — the device does not throttle (2026-10-31).** 64 bodies, 1200 s of continuous load: physics p50 held **2.03–2.10 ms** and p95 **2.12–2.36 ms** across 19 minutes with **0 of 3600 samples over budget in every bucket**. No measurable thermal degradation. **PERF-11 substantially met, not formally:** the log truncated mid-report so the final bucket and RESULT line were lost (I-76) — recorded numbers span 0–19 min, not the 19–20 min window. Fixed (durable CSV via explicit `flush()`); a clean artifact is one more 21-minute run, exported and build-verified. **The remaining PERF-7 gap is now a device, not a duration** — the A16 is above the floor and the A11 is unreachable (I-55). Also found: I-73 **confirmed** (0/3600 breaches with no in-tick prints, I-77) and a ~2x non-thermal run-to-run variance in on-device MagnetoForce timing (I-78).

All four phases (0–3) pass on desktop, and the iOS pipeline is **proven end to end on
the A16** — build, sign, install, launch, and read the output back. Signing is no longer
a blocker; it needs a GUI session on the mini, so each new build costs one Run press,
which is why the suite walks every scene in a single launch. **Eight packaging and
measurement traps** have been found and fixed (I-43–I-49, I-65, I-66); every one of them
exited 0 or failed with a blank message, and none pointed at its own cause — the pattern
is catalogued in [../docs/device-runbook.md](../docs/device-runbook.md).

**Phase 3 done** — pulse and AC as pure modulation of $\mathbf{m}(t)$: "throw" peaks at
exactly the configured 3.00× and decays back; "spin-up" drives a free magnet back and
forth 16 times in 2 s at 4 Hz. FS-17 clamps frequency *before* use, so a requested 400 Hz
is bounded rather than aliased. **A genuine Magpylib LUT bake** for a hero cylinder —
64 KB, axisymmetric — with the **refusal path** verified against tampering, truncation,
bad magic, a future version and a missing file. TWIN-2a confirms the arcade model is
directionally honest: $r^{-3.31}$ against Magpylib's $r^{-3.06}$.

**Phase 2 done** — all five material classes; every parameter now has a derivation;
emitter budget enforced and profiled (R-3 downgraded, measured 1.36× at the cap not 9×);
R-9 closed on measurement.

**Phase 1 done** — build a clump, feel it get heavier (20 → 62 kg), reverse polarity
without flinging ferro, throw it with 24/24 carrying momentum. $\tau_{\max}$ validated.

**Phase 0 closed** — criterion 1 at physics p95 3.30 ms and criterion 2 at 3.02 ms,
against a 5 ms budget.

**Document(s):** [../docs/device-runbook.md](../docs/device-runbook.md) — the active
document: verified build/export commands, the four silent traps, and what still needs a
human. [../activity_log.md](../activity_log.md) — full record, 49 tracked issues, six
falsified rules. [docs/implementation-plan.md](../docs/implementation-plan.md),
[docs/requirements.md](../docs/requirements.md).

## Status tracker

| Item | State |
|---|---|
| Phase 0 — vertical slice | **Pass on device (release, 2026-10-31)** — criterion 1 p95 2.22 ms, criterion 2 p95 **0.846 ms** against a 5 ms budget |
| Phase 1 — latch and materials | **Pass on device (release)** — clump / heft 20→62 kg / reverse / throw, verdict `PASS (iOS)` |
| Phase 2 — modules | **Pass on device (release)** — three modules play differently; emitter budget enforced (8 active, 3 culled) |
| Phase 3 — verbs and fidelity | **Pass on device (release)** — pulse 3.00×, AC drives 16×; Magpylib LUT with refusal path (LUT bake verified headlessly only) |
| Headless suites | 4 green — 89 + 800,327 + 21 + 20 checks |
| iOS build + export | **Proven both configurations (2026-10-31)** — Xcode 27.2 on macOS 26.7.2; `template_debug` ran on device, `template_release` built and exported with the release engine verified byte-for-byte. Six packaging traps found and recorded; all six exited 0 (`docs/device-runbook.md`) |
| **PERF-7 device gate** | **NOT satisfied — one gap left, and it is hardware.** Release build measured (I-72): **2.92 ms of 6 ms at 64 bodies**. 20-minute soak run (I-76): **no measurable throttling**, 0/3600 over budget in all 19 recovered buckets, so PERF-11 is substantially met and needs only a clean re-run for the final bucket. What remains is **a device at or below the floor**: the A16 is above it, the A11 is unreachable (I-55, `Pairing State: unsupported`), and §2a pre-committed that an iPhone 15 pass must not be recorded as PERF-7 satisfied. I-40 stays reopened |
| Playtest (R-2) | Not done |
| Debug overlay (PR-12 / R-4) | Data surface exists; rendered overlay does not |
| Open issues | **7** — I-8, I-14, I-23, **I-40 (reopened)**, **I-55**, **I-76 (soak final bucket lost; fixed, needs clean re-run)**, **I-78 (~2x MagnetoForce scheduling variance on device)**. Closed this session: I-39, I-42–I-54, I-65, I-66, I-69, I-70, **I-73 (confirmed and fixed, I-77)**. I-53 corrected |
| Critical open risk | **None critical. R-1 is verified on device** — the release run reports 0 NaN/inf, 0 settled penetration and 0 velocity spikes across `0d`, the `0c.3` soak and all four sweep points, with clamp activation 3.3%. The dipole singularity was the one P0 risk and it holds on hardware |

**Honest status line: functionally complete, performance measured to protocol except
for the soak and the device.** The whole suite runs on an A16 release build at roughly
**2× headroom**, PR-5 clean. What is still missing is not code: a 20-minute thermal soak,
and a handset at or below the performance floor. Both are procurement and patience, not
engineering — which is the best place for the remaining risk to sit.

## Next: the iOS run

**Hardware is in place.** Both iPhones are USB-attached to `bobs-mac-mini` (Tailscale,
64 GB, 3.3 TB free); `libimobiledevice` is installed there, giving device detection and
`idevicesyslog` capture **without Xcode**. The whole run is drivable remotely over SSH.

**Xcode 27.2 is installed on bobs-mac-mini and the iOS extension builds.** `I-39 closed`
— the `.a` filename guessed blind in August matches the real build exactly. Staged there
with no sudo needed: project, godot-cpp, SCons, the built iOS GDExtension, Godot 4.7.2
(identical build to the Air), 1.2 GB export templates, and an iOS export preset.

**Two things still need you**, both one-offs:

```
ssh -t bobs-mac-mini "sudo xcode-select -s /Applications/Xcode-27.2.0.app"
```

and a signing certificate — Xcode → Settings → Accounts → add Apple ID (GUI, once;
`security find-identity` reports 0 valid identities). Then the device run is mine.



**Xcode is missing on every machine.** Command Line Tools have no
`iphoneos` SDK. Plus a one-time GUI pass for signing, and keychain unlock for `codesign`
over SSH. Checklist: [docs/device-runbook.md](../docs/device-runbook.md).

**The phones are not the floor.** The A11 iPhone 8 Plus *would* have been the lower
bracket, but Xcode 27.2 cannot deploy to it (I-55); iPhone 15 (A16) is *faster* than the
A15 SE this project pins. (The iPhone 6 Plus named in earlier revisions of this note is
no longer attached — do not plan around it.)
So the run is a **strong negative test and a weak positive one** — a failure on an A16 is
decisive, a pass says little about a Snapdragon 7-series, and **a pass cannot close
PERF-7** (I-40).

**Expect it to be tight even so.** Desktop headroom at 64 bodies is ~15%. The response to
a failure is pre-agreed: reduce body count, radius, or solver islands — never fidelity.

