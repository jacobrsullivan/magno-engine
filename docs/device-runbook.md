# Device Runbook — satisfying PERF-7

**Status (2026-10-31): the toolchain is ready and the iOS build is proven; nothing has
run on a phone yet.** The export pipeline now produces a complete, engine-linked Xcode
project on `bobs-mac-mini`. The Team ID is now known (`K5S394CGBZ`) and set in both
export presets. **The one remaining blocker is the development certificate, and it can
only be minted from a GUI session** — see the keychain finding below. Every number in this repo is still from an M3 laptop, and PERF-1 is
explicit that desktop is never a valid gate measurement.

> Host, device and toolchain facts (UDIDs, iOS versions, Xcode paths, what works
> over SSH) are maintained in the operations repo:
> `~/Desktop/operations/fleet/ios-devices.md`. This runbook covers only what PERF-7
> needs; that doc is the source of truth for the machines themselves.

## What an iPhone does and does not settle

Testing on iPhone is worth doing **now** — it is the single highest-value measurement
available and it needs no purchase. But be clear about what it proves.

| | |
|---|---|
| **Settles** | Whether the engine holds its budget on *real mobile hardware*: thermal throttling, a mobile GPU, a mobile scheduler, a shared memory bus. None of that exists on the laptop. |
| **Does not settle** | The **Android floor**. [performance.md](performance.md) §2a defines the target as the 30th percentile of the install base. An A15 iPhone SE sits well above that, and a Snapdragon 7-series mid-ranger is meaningfully slower. |

**Passing on iPhone does not imply passing on the Android floor.** iOS is the favourable
half of the target range. Treat an iPhone pass as "the design is not obviously broken on
mobile", not as PERF-7 satisfied.

**Use the oldest iPhone available** (PERF-10). An iPhone 11 or SE is a far better floor
proxy than a recent Pro, and the older the unit the more the result means.

### The available pair brackets the floor (revised 2026-10-31)

A second iPhone enumerated after the mini rebooted, and it changes the value of the run:

| Device | UDID | SoC | iOS | Position vs the pinned A15 SE |
|---|---|---|---|---|
| iPhone 8 Plus (`iPhone10,5`) | `4a81a521…` (40-hex, pre-A12 form) | **A11** (2017) | 16.7.16 | **Below** the floor — but 🚨 **not deployable**, see below |
| iPhone 15 (`iPhone15,4`) | `00008120-…` (ECID form, A12+) | A16 (2023) | 18.2 | Above the floor |

> **UDIDs are abbreviated on purpose.** This repository is intended to be open-sourced,
> and a UDID is a stable hardware identifier for someone's personal handset — published
> gratuitously it invites provisioning-flavoured social engineering and dates the
> document. Get the real values from the machine with `idevice_id -l`, or from the
> private fleet record at `operations/fleet/ios-devices.md`. Every command below takes a
> `<udid>` argument; nothing here needs the literal value to be readable.

This is a better gate than one device could give, and better than the earlier note in
this file claimed:

- **A11 passes** → PERF-7 clears with margin; the floor is proven from below.
- **A11 fails, A16 passes** → the budget is *bounded between two known SoCs*, which is a
  real measurement rather than an open question.

> 🚨 **Blocked (2026-10-31): Xcode 27.2 cannot use the 8 Plus at all.** CoreDevice
> reports `Pairing State: unsupported` for `iPhone10,5`; it is absent from
> `xcodebuild -showdestinations` entirely (not merely ineligible), appears in
> `xctrace list devices` only as an offline `Unknown`, and there is no iOS 16 bundle in
> `~/Library/Developer/Xcode/iOS DeviceSupport/`. This was checked **with Developer Mode
> enabled, pairing validated, and the handset booted and unlocked**, so the usual
> explanations are all excluded. Note that `libimobiledevice` pairing and CoreDevice
> pairing are *different mechanisms*: `idevicepair validate` succeeds and `ideviceinfo`
> answers normally, so the device looks healthy while being unusable to the toolchain.
>
> **So I-40 is reopened, not superseded.** The lower bracket is unavailable until one of:
> an older Xcode that still supports iOS 16 devices (may not run on macOS 26.7.2);
> installing a signed `.ipa` via `ideviceinstaller` over the `libimobiledevice` path that
> does work (likely blocked by free-account provisioning, which registers UDIDs through
> Xcode); or accepting an **A16-only** measurement with the floor unbracketed from below.
> Options are recorded in `~/Desktop/operations/fleet/ios-devices.md`; none is verified.

Run **both** if the A11 becomes deployable, A11 first. Until then only the A16 can run,
which is the weak positive test I-40 originally warned about.

## Remote path: bobs-mac-mini (surveyed 2026-10-25)

Both iPhones are USB-attached to `bobs-mac-mini`, reachable over Tailscale
(`ssh bobs-mac-mini`, `100.126.167.106`). The whole run can be driven remotely **once
Xcode is installed there** — nothing about it needs the Air.

| | State (re-verified 2026-10-31) |
|---|---|
| **macOS 26.7.2**, M4 Pro, 64 GB | Ready — updated from 26.5.2 to clear Xcode 27.2's 26.6 minimum |
| Both iPhones on USB | Detected via `idevice_id -l`. `system_profiler SPUSBDataType` returns nothing over SSH, and `ioreg | grep -c iPhone` counts *nodes*, not devices — trust neither |
| Homebrew `/opt/homebrew/bin` | Present, **not on the SSH PATH** — use full paths or export it |
| `libimobiledevice` | **Installed.** `idevice_id -l`, `ideviceinfo`, `idevicesyslog` — all without Xcode |
| **Xcode 27.2** (27B52) | **Installed** at `/Applications/Xcode-27.2.0.app`, `xcode-select` pointed at it, `-runFirstLaunch` complete (`-checkFirstLaunchStatus` exits 0), iOS 27.2 SDK present |
| Godot 4.7.2 + export templates | **Installed**, `ios.zip` verified intact (193 MB) |
| SCons | `/Users/bob/magno-engine/.buildenv/bin/scons` (project venv, not on PATH) |
| iOS GDExtension | **Builds and links.** `libmagnetoforce.ios.template_debug.xcframework` |
| iOS export | **Proven.** Exit 0, engine-linked Xcode project, all 8 scenes in the `.pck` |
| Code-signing identities | **None yet — the only remaining blocker.** Must be minted by a GUI build; cannot be done over SSH |
| Signing team | **`K5S394CGBZ`** — in `project.pbxproj` and both `export_presets.cfg` copies |
| Attached phones | iPhone 15 (A16, iOS 18.2) — **eligible run destination**. iPhone 8 Plus (A11, iOS 16.7.16) — Developer Mode now on, but 🚨 **unusable by Xcode 27.2** |
| `TARGETED_DEVICE_FAMILY` | **Fixed 2026-10-31.** Was `2` (iPad only), so every iPhone destination was ineligible; now `"1,2"` |

> **The keychain question is settled (2026-10-31), and the answer is harder than the
> earlier wording here suggested.** `security show-keychain-info` on `bob`'s login
> keychain returns `User interaction is not allowed`: a non-GUI SSH session **cannot
> unlock it at all**. So `codesign` over SSH is *impossible*, not merely unverified, and
> any build step that signs must run in a GUI session (Screen Sharing or at the machine).
> This earlier text called `find-identity` "not a reliable read" and offered
> `find-certificate` as a cross-check. That understated it in one direction and
> overstated the remedy in the other:
>
> - **`0 valid identities found` over SSH is not evidence that no certificate exists.**
>   The query cannot see the keychain either way, so a `0` means nothing — do not treat
>   it as a negative result (it is the same error class as I-49: a check that cannot see
>   what it is checking for).
> - **Read the filesystem instead.** Provisioning profiles land in
>   `~/Library/Developer/Xcode/UserData/Provisioning Profiles/`, and older Xcode used
>   `~/Library/MobileDevice/Provisioning Profiles/` — **check both**; checking one and
>   concluding "no profile" is how I misread this the first time.
> - The WWDR intermediate CA being present still means only that Xcode has talked to
>   Apple's developer services. It does **not** mean a development certificate exists.

> **macOS / Xcode version pairing — RESOLVED 2026-10-31** (mini is on **26.7.2**, the
> GUI launches, `xcode-select -p` now resolves to `/Applications/Xcode-27.2.0.app` so
> `xcodebuild` no longer needs a `DEVELOPER_DIR=` prefix). Kept because the failure mode
> recurs on any fresh machine: Xcode 27.2 requires **macOS 26.6+**. On 26.5.2 the
> command-line tools work fine — `xcodebuild` runs, the iOS SDK is present, the
> GDExtension builds — but **the GUI app refuses to launch**, which blocks the signing
> certificate. A CLI smoke test does not clear the GUI requirement. Either keep macOS at
> or above the Xcode's minimum, or install the matching older Xcode.

### Installing Xcode — attempted remotely 2026-10-25, blocked on credentials

Both routes hit a password I will not enter on your behalf:

| Route | Outcome |
|---|---|
| `mas install 497799835` | **Dead end — do not retry.** Needs `sudo`, and once given a terminal it **hangs indefinitely**: zero CPU, zero disk growth, and *no store-daemon log output at all*, so it never reaches the App Store machinery. This is the known `mas install` breakage on current macOS. Two stuck processes had to be killed |
| **`xcodes`** (developer.apple.com `.xip`) | **The working route.** v2.1.0 installed, plus `aria2` for parallel download. Needs **Apple ID credentials**, which the user types — latest stable is **27.1 (27A9275)** |

**One useful finding: most of this does not actually need root.** `bob` is an admin and
**`/Applications` is writable without `sudo`**, so an Xcode that lands there by drag,
`xip -x`, or `xcodes` needs no elevation to install. Only two steps do:

- `xcode-select -s` — **avoidable.** Export `DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer`
  instead and nothing needs root.
- `xcodebuild -runFirstLaunch` — not avoidable, but it is one command, once.

So the minimum you have to do by hand is small. Either:

```
ssh -t bobs-mac-mini "/opt/homebrew/bin/xcodes install --latest"
```

`-t` matters: `xcodes` prompts for Apple ID, password and 2FA code interactively, and
without a terminal those prompts have nowhere to go. `aria2` is installed so the ~15 GB
download runs on parallel connections.

Then once, for the components:

```
ssh -t bobs-mac-mini "sudo xcodebuild -runFirstLaunch"
```

**Everything after that is scriptable over SSH and I can take it from there** — Godot and
export templates, the iOS GDExtension build, export, install to device, and log capture
via `idevicesyslog`. The remaining human step is the signing certificate: Xcode →
Settings → Accounts → add Apple ID, which is a one-time GUI pass.

### What still needs a human at the machine

Steps 1 and 2 of the original list are **done**. What is left:

1. **A signing certificate.** No development cert has been issued yet — established
   from the *filesystem* (no provisioning profile at either path), not from
   `find-certificate`, whose result over SSH is not load-bearing either way. Adding the
   Apple ID alone does not mint one; on a free account Xcode issues it when it first
   builds a project with a team selected. So: open
   `/Users/bob/magno-build/ios/MagnetoCore.xcodeproj`, confirm the team under Signing &
   Capabilities, and build once. That also installs to the device.
   > **This must happen in the GUI.** It is not a convenience — the keychain cannot be
   > unlocked over SSH, so there is no headless route to the first signed build.
2. ~~**The Team ID.**~~ **Done.** It is **`K5S394CGBZ`**, now written into
   `application/app_store_team_id` in *both* copies of `export_presets.cfg` (local and
   the mini). A public 10-character identifier, not a secret.
   > **It was not harmless.** The placeholder **`XXXXXXXXXX`** I put there to satisfy
   > Godot's non-empty check was baked straight into the exported `project.pbxproj`, and
   > failed the first Xcode build with `No Account for Team "XXXXXXXXXX"` plus a
   > cascading `No profiles for 'com.magnetocore.engine' were found`. A placeholder that
   > satisfies a validator still propagates downstream (I-52).
3. ~~**Keychain unlock for `codesign` over SSH.**~~ **Settled: not possible.** A non-GUI
   session cannot unlock the login keychain, so every signing build needs a GUI session.
   This is a standing constraint on the whole pipeline, not a one-off for the first
   install — budget for it whenever a rebuild is required.
4. ~~**Developer Mode on the iPhone 8 Plus.**~~ **Done 2026-10-31** —
   `idevicedevmodectl enable -u <udid>` (arms, reboots,
   confirms); verified `enabled` by `idevicedevmodectl list` and `true` by `ideviceinfo`.
   **It did not make the phone usable** — see the blocked note in the bracketing section.
   I had recorded the bare `devicectl` ECID row as the signature of Developer Mode being
   off; that was a cause inferred from a correlation and it was wrong, since the row
   persisted after enabling (I-53 corrected).

Everything after that — build, install, launch, capture, teardown — is scriptable over
SSH. `idevicesyslog -u <udid>` streams the device console, so the scenes' own
`print()` verdicts come back without Xcode in the loop.

### Which phone

**The iPhone 15 (A16), because it is currently the only one that can run the build.**
The iPhone 8 Plus clears the preset's 15.0 deployment minimum and sits *below* the pinned
A15 floor, which would make it the measurement that carries weight — but Xcode 27.2
cannot deploy to it (see the bracketing section). Treat an A16-only pass as a weak
positive, not as PERF-7 cleared.

The earlier guidance here — "use the iPhone 15, the only usable one" — was written when
the A11 had not enumerated, and the device it dismissed as an iPhone 6 Plus
(`f770dea4…`) is no longer attached. Do not plan around that UDID.

## Build and export — verified working 2026-10-31

Both commands run on `bobs-mac-mini` over SSH. **I-39 is closed:** the `.gdextension`
entries were wrong and have been corrected.

### 1. Build the iOS GDExtension

```bash
DEVELOPER_DIR=/Applications/Xcode-27.2.0.app/Contents/Developer /Users/bob/magno-engine/.buildenv/bin/scons -C /Users/bob/magno-engine/magnetoforce platform=ios target=template_debug arch=arm64 IOS_TOOLCHAIN_PATH=/Applications/Xcode-27.2.0.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain -j10
```

For a **release** build — which is what PERF-2 requires for any recordable number — use
`target=template_release` instead. Verified 2026-10-31; godot-cpp's release archive is
built by the same invocation and the post-action merges it.

`IOS_TOOLCHAIN_PATH` is a **SCons variable, not an environment variable** — exporting it
does nothing and the build dies with `clang++: No such file or directory` (I-46).
`arch=arm64` is required or godot-cpp emits `universal` object names. SConstruct wraps
the resulting `.a` into an `.xcframework` as a post-action, and also copies
`magnetoforce/params/default.params` into the addon — the sheet has to be under `res://`
to be exportable at all (I-65).

### 2. Export the Xcode project

```bash
DEVELOPER_DIR=/Applications/Xcode-27.2.0.app/Contents/Developer /Applications/Godot.app/Contents/MacOS/Godot --headless --path /Users/bob/magno-engine/game --export-debug iOS /Users/bob/magno-build/ios/MagnetoCore.xcodeproj
```

Use `--export-release` for a release build, into a **separate output directory** so the
debug and release projects do not overwrite each other. Verified 2026-10-31 into
`/Users/bob/magno-build/ios-release/`.

The preset sets `application/export_project_only=true`, so Godot emits an **unsigned**
Xcode project and stops — no certificate needed for this step.

🚨 **`export_filter="all_resources"` does NOT mean all files.** It packs only types
Godot recognises as resources, so any plain data file — the parameter sheet included — is
dropped from the `.pck` with no warning and exit code 0, even with a correct `res://`
path and the file sitting in the project. It must be named in `include_filter`; the
preset carries `include_filter="*.params"` for exactly this reason (I-66). If you add
another runtime data file in any format Godot does not import, add it there too.

### 2b. Prove it builds before anyone presses Run

**Signing needs the GUI; building does not.** This runs headlessly over SSH and
exercises compile, static link, dSYM and product validation — everything except the
signature (I-71):

```bash
DEVELOPER_DIR=/Applications/Xcode-27.2.0.app/Contents/Developer xcodebuild -project /Users/bob/magno-build/ios-release/MagnetoCore.xcodeproj -scheme MagnetoCore -configuration Release -destination 'generic/platform=iOS' CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO build
```

Then inspect the **built binary**, which beats inspecting the export — it is positive
proof rather than inference:

```bash
nm -gU <DerivedData>/Build/Products/Release-iphoneos/MagnetoCore.app/MagnetoCore | grep magnetoforce_library_init
```

Expect the entry symbol plus a large count of `MagnetoField` symbols. **Run this before
every device build.** A Run press costs a human round trip; this costs nothing.

🚨 **Check the signing identity for the configuration you will actually build.**
`application/code_sign_identity_release=""` makes Godot write
`CODE_SIGN_IDENTITY = "Apple Distribution"` into the Release config, and a personal team
cannot issue a distribution identity — so the build fails with *conflicting provisioning
settings*. Set it to `"Apple Development"`. The debug project carries the same bad value
in its own Release config and never trips it, because its scheme builds Debug (I-70).
When comparing a debug and a release export, diff **all** Debug/Release build settings
rather than the two you happened to think of.

### 3. Verify the engine is actually in it — do not skip this

**Exit code 0 does not mean MagnetoForce shipped.** Pointed at the wrong library form the
export succeeds and silently produces an app with no engine in it (I-43). Check:

```bash
find /Users/bob/magno-build/ios -iname '*magnetoforce*'
```

Expect the `.xcframework`, its `ios-arm64/*.a` slice, and a non-zero count for
`grep -c magnetoforce_library_init .../MagnetoCore.xcodeproj/project.pbxproj`. Search the
**whole tree** — a shallow `-maxdepth` reports a false negative, because the library
lands six levels down at `MagnetoCore/dylibs/addons/magnetoforce/bin/` (I-49).

### The traps this pipeline hid

Every one produced either a blank error or a clean exit, and none pointed at its own cause:

| Trap | Symptom | Rule |
|---|---|---|
| Missing ETC2/ASTC (I-47) | **Blank** configuration error on iOS *and* macOS; Linux fine | Apple platforms need `rendering/textures/vram_compression/import_etc2_astc=true` |
| `#` comment in `.gdextension` (I-45) | `[libraries]` silently voided | Godot `ConfigFile` comments are **`;`** |
| Bare `.a` path (I-43) | Exit 0, no engine in the app | Must be a static `.xcframework` |
| Arch suffix in key (I-44) | `No "arm64" library found` | Use plain `ios.debug`, no arch tag |
| Data file not a resource (I-66) | Exit 0, file absent from the `.pck` | Name it in `include_filter` — `all_resources` does not mean all files |
| `res://..` runtime path (I-65) | Loads on desktop, missing on device | Nothing above the project root can be exported; keep runtime data under `res://` |

**The shape they share: the failure is at export or packaging time, the symptom appears
at run time on the device, and the exit code is 0.** So verify the artifact, never the
exit code — grep the `.pck` and the `pbxproj` for the things that are supposed to be in
them before spending a signing pass. Two of these were caught that way; the two that
were not cost a device run each.

A Linux export is the cheapest way to tell "project is broken" from "Apple platform is
misconfigured" — it needs no Apple tooling and localised I-47 in one run.

## Run, in this order

Cheapest and most diagnostic first. Each scene prints its own pass/fail verdict.

| # | Scene | Settles |
|---|---|---|
| 1 | `scenes/static_clump.tscn` | **Exit criterion 2** — pure Jolt, no field code. If this fails, nothing downstream matters (I-14) |
| 2 | `scenes/gate_0d.tscn` | **Exit criterion 1** — 40 cubes, live player control, PR-5 5a–5e |
| 3 | `scenes/soak_0c3.tscn` | **PR-5 soak** at four densities |
| 4 | `scenes/phase1_playable.tscn` | Clump / heft / reverse / throw |
| 5 | `scenes/phase2_modules.tscn` | Three modules, emitter budget |
| 6 | `scenes/phase3_verbs.tscn` | Pulse and AC |

Then the **PERF-8 sweep**: `gate_0d` at `cube_count` 8 / 16 / 32 / 64, which is what
finally answers ATT-Q3 on real hardware.

**Measurement discipline** (PERF-1..PERF-5, PERF-11): release build, on device, after a
**20-minute thermal soak**, reporting p95 — not the mean, and not the first run.

## What to expect, and the pre-agreed response

Desktop headroom at 64 bodies is ~15% against the 5 ms budget, on a machine plausibly
3–8× faster than a mid-range phone. **On that arithmetic criterion 1 is more likely to
fail than pass**, and that is the honest expectation to hold going in.

If it does fail, the response is already agreed
([implementation-plan.md](implementation-plan.md) §4): **reduce body count, radius, or
solver islands — never add fidelity.** Compound absorption already took the largest
solver-island win available, so body count and field radius are the remaining levers.

## After the run

1. Record the exact device model in [performance.md](performance.md) §2a — it stops
   being "TBD" the moment a real number exists.
2. Append the numbers to [../activity_log.md](../activity_log.md).
3. Close or re-scope I-14 and the PERF-7 line in the roadmap.
4. If the Android floor still matters for launch, the purchase is still outstanding —
   an iPhone pass does not remove it.
