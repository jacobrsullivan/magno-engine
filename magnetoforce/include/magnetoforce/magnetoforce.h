// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// MagnetoForce — headless field core.
//
// Pure function over contiguous arrays. No Godot types, no nodes, no allocation in
// the hot loop. See docs/architecture.md §4 and §6.
//
// Phase 0b scope (docs/implementation-plan.md):
//   - Two-pole source only. No point-dipole band (FS-7c).
//   - Ferromagnetic and inert material classes only.
//   - No latching; MagnetoStep reports the suppression flag but does not act on it.
#ifndef MAGNETOFORCE_H
#define MAGNETOFORCE_H

#include <cstddef>
#include <vector>

namespace mf {

struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;
};

// Attachment states (ATT-2 state machine). One per body, owned by the caller and
// carried across ticks — MagnetoStep stays pure by taking them in and out.
enum class Latch : int {
    Free       = 0,  // outside the field, or inside but unheld
    Captured   = 1,  // inside the radius, still a free body
    Contacting = 2,  // colliding with the core or the assembly
    Latched    = 3,  // constraint owns it; MagnetoForce applies nothing (ATT-2)
    Released   = 4,  // constraint broken; field resumes next tick
};

// Material classes (PR-3). Only Ferro and Inert are implemented in 0b.
enum class Material : int {
    Inert = 0,
    Ferro = 1,
    PermanentMagnet = 2,  // Phase 1 — fixed moment, attracts OR repels, aligns
    Conductive = 3,       // Phase 2 — velocity-dependent eddy drag, no attraction
    Diamagnetic = 4,      // Phase 2 — weak force DOWN the gradient of B^2
};

// Designer-authored parameters. Values and derivation rules:
// docs/subsystems/parameters.md.
struct Params {
    double r_core      = 0.5;    // m
    double R_latch     = 0.75;   // m
    double R_near      = 3.0;    // m
    double R_field     = 4.0;    // m
    double delta       = 0.05;   // m, FS-3 softening inset
    // FS-7b falloff shaping. R_phys is the radius inside which force falloff stays
    // physical — a DIFFERENT concern from R_near, which is the field-model LOD
    // boundary. Conflating them put the shaping in the wrong band; see
    // activity_log I-6.
    double R_phys      = 1.125;  // m, = 1.5 * R_latch (saturation onset)
    double falloff_p   = 2.0;    // designer target effective exponent
    // Compensation exponent applied beyond R_phys, solved by tools/fit_params.
    // 0 = pure physical falloff. Physical is NOT r^-4 for induced ferro; measured
    // 2.8 near the core to 6.8 far out (activity_log I-6).
    double falloff_comp = 4.48047;  // fitted, tools/fit_params
    double F_max       = 72.0;   // N, FS-4 clamp
    double tau_max     = 10.8;   // N·m, FS-4 clamp; = F_max * r_obj_ref
    double r_obj_ref   = 0.15;   // m, reference object half-extent
    double chi         = 1.65364e7;  // fitted, tools/fit_params (0.3 m ref body)
    // MAT-5: conductive eddy-drag gain. F = -sigma * V * |B|^2 * v_perp.
    // Fitted so a ring entering at 3 m/s loses half its speed over 1 m.
    double sigma       = 2.62712e13;  // fitted, tools/fit_params
    // MAT-7: diamagnetic gain. Force runs DOWN the gradient of B^2 and must stay
    // perceptible without ever dominating a scene.
    double dia_gain    = 2.0e10;
    // FS-13: hard cap on active emitters. Cost is O(E*N), so this is a cap, not a
    // guideline (R-3). Modules beyond it keep their collision mass and stop emitting.
    int    emitter_max = 8;
    // v0.2: hard cap and coupling gain for pairwise body-to-body permanent-magnet
    // evaluation. Up to pairwise_max unlatched PermanentMagnet bodies emit two-pole
    // fields onto peer bodies each tick; set pairwise_gain = 0.0 to disable.
    int    pairwise_max  = 16;
    double pairwise_gain = 0.35;
    // FS-17: AC frequency ceiling. Kept well below the 60 Hz step so modulation cannot
    // alias against the fixed tick — at 8 Hz there are 7.5 samples per cycle.
    double ac_freq_max = 8.0;
    double pulse_gain  = 3.0;   // peak multiplier at the top of a pulse envelope
    double m_sat       = 1.90418e6;  // fitted, tools/fit_params
    double gain_attract = 1.0;
    double gain_align   = 0.5;

    // --- scale and body-size floor (parameters.md §6) ---
    // Core radius is FIXED at 0.5 m (PARAM-12): the only value where overlap margin,
    // mass ratio and capture time are simultaneously healthy. Changing it is a
    // decision, not a retune.
    // Field reach is ABSOLUTE, not proportional to the core (PARAM-13):
    //   R_field = R_latch + field_reach.
    double field_reach   = 3.25;   // m
    double v_impact_max  = 9.0;    // m/s, MEASURED max in the 0d slice (not 6.06 single-body)
    double overlap_k_max = 0.3333; // allowed overlap as a fraction of half-extent

    // --- attachment (ATT-3, ATT-7, ATT-9) ---
    int    latch_dwell_ticks  = 6;     // ATT-9: minimum dwell, prevents flutter
    double latch_force_frac   = 0.25;  // ATT-3: attraction >= this fraction of F_max
    double break_field_frac   = 0.15;  // ATT-7: break below this fraction of moment_max
    double break_impulse      = 8.0;   // ATT-7: N.s; = mass * v_ref (2 kg * 4 m/s)
    // Player full-strength moment. Units are arbitrary game units (PR-11); this is
    // the scale anchor the derived constants are fitted against. See activity_log I-5.
    double moment_max   = 100.0;
};

// An extra field source contributed by a latched module (PR-9). Budgeted: only the
// first Params::emitter_max are evaluated, and the rest are reported as culled rather
// than silently dropped (FS-14).
struct Emitter {
    Vec3   position;
    Vec3   axis   = {0.0, 1.0, 0.0};
    double moment = 0.0;
};

struct Emitters {
    const Emitter* items = nullptr;
    std::size_t    count = 0;
};

// FS-16: modulation of m(t). Pulse and AC give the "throw" and "spin-up" verbs
// without a Maxwell solve — they only shape the moment's magnitude over time.
enum class Mode : int {
    DC    = 0,   // constant, the Phase 0-2 behaviour
    Pulse = 1,   // one-shot impulse envelope: fast attack, exponential decay
    AC    = 2,   // low-frequency sinusoid; frequency bounded by FS-17
};

// The player-driven core (PR-2).
struct Lut;
struct Core {
    Vec3   position;
    Vec3   axis   = {0.0, 1.0, 0.0};  // unit m-hat
    // |m|, signed by polarity. Defaults to Params::moment_max; the player dial
    // scales it between -moment_max and +moment_max (PR-2).
    double moment = 100.0;

    // --- FS-16 modulation ---
    Mode   mode        = Mode::DC;
    double time_s      = 0.0;   // seconds since the mode began; host advances it
    double ac_freq_hz  = 4.0;   // AC only; clamped to Params::ac_freq_max (FS-17)
    double pulse_tau_s = 0.15;  // Pulse only; decay constant of the envelope

    // Optional baked axisymmetric near-field lookup table (PR-14 / TWIN-3).
    // When non-null and valid, FieldAt samples the LUT inside its (r_max, z_max)
    // domain and smoothly falls back to the two-pole analytic model outside it.
    const Lut* lut     = nullptr;
};

// Struct-of-arrays body state. Caller owns the storage (architecture.md §4).
struct Bodies {
    const Vec3*     position = nullptr;
    const Vec3*     velocity = nullptr;
    const Material* material = nullptr;
    const double*   volume   = nullptr;
    const double*   radius   = nullptr;  // object half-extent, for FS-3
    // World-space magnetic moment, permanent magnets only (MAT-6). The host rotates
    // the body's local moment axis by its current basis. Ignored for other classes;
    // nullptr means every permanent magnet contributes nothing.
    const Vec3*     moment   = nullptr;
    // Host-provided contact flag. FS-5 requires r <= R_latch AND contacting; the
    // radius alone is not the predicate (activity_log I-9). nullptr = never touching.
    const unsigned char* contacting = nullptr;
    // Body mass, for the ATT-7 break impulse. nullptr = 1.0 kg.
    const double*   mass     = nullptr;
    // v0.3 (E-2): optional per-body latch eligibility flag (0 = never latch,
    // non-zero = eligible). nullptr = all bodies eligible.
    const unsigned char* can_latch = nullptr;
    // v0.3 (E-2): optional per-body multiplier on Params::break_impulse.
    // nullptr = 1.0 for every body.
    const double*   break_scale = nullptr;
    // v0.3 (E-5): optional shape anisotropy in [0, 1] for Ferromagnetic bodies.
    // nullptr (or 0.0) = isotropic sphere/cube (zero alignment torque, MAT-4c).
    // > 0.0 = elongated bar/girder whose easy axis is the direction of moment[i];
    // receives bi-directional alignment torque toward +/- B while remaining
    // purely attractive under either polarity (MAT-4).
    const double*   anisotropy = nullptr;
    std::size_t     count    = 0;
};

// Attachment state carried across ticks. Caller owns the storage; MagnetoStep reads
// and writes it, which keeps the step a pure function of its inputs.
// MagnetoForce DECIDES latch/break; the host EXECUTES it (architecture.md §7).
struct LatchIO {
    Latch*         state       = nullptr;  // in/out
    int*           dwell       = nullptr;  // in/out, ticks in the current state
    unsigned char* latch_event = nullptr;  // out: create the constraint this tick
    unsigned char* break_event = nullptr;  // out: destroy the constraint this tick
    // Host-measured impulse on the body this tick, for ATT-7. nullptr = 0.
    const double*  impulse     = nullptr;
};

// Per-body outputs. Caller-provided, count-sized.
struct Out {
    // FS-14: emitter budget outcome. Overflow is deterministic and reportable, never
    // a silent degradation — the debug overlay reads these (AUTH-5).
    int   emitters_active = 0;
    int   emitters_culled = 0;
    // v0.2: pairwise permanent-magnet budget outcome.
    int   pairwise_active = 0;
    int   pairwise_culled = 0;

    Vec3* force  = nullptr;
    Vec3* torque = nullptr;
    // FS-5: body is inside R_latch and the constraint system should own it.
    // MagnetoForce has already zeroed its attraction for this body.
    bool* suppressed = nullptr;
    // FS-4: the clamp was active for this body. Sustained activation in normal play
    // is a tuning bug, not a safety net doing its job (PARAM-5).
    bool* clamped = nullptr;
};

// Evaluate one tick. Pure: same inputs always give the same outputs.
// Pass latch = nullptr to run without attachment (the 0b configuration).
void MagnetoStep(double dt, const Core& core, const Params& p,
                 const Bodies& bodies, Out& out, LatchIO* latch = nullptr,
                 const Emitters* emitters = nullptr);

// Field of the two-pole source at a world point. Exposed for tests and for the
// debug overlay; not part of the hot-loop API.
// PR-14 / TWIN-3: a baked near-field lookup for a hero magnet whose analytic form is
// not worth deriving. Axisymmetric in (r, z), so it is ~64 KB rather than megabytes.
//
// TWIN-5/TWIN-6: the file carries a checksum and the loader REFUSES a mismatch. A
// silently stale LUT is worse than no LUT — it would look like a tuning problem forever.
struct Lut {
    int    n_r = 0, n_z = 0;
    double r_max = 0.0, z_max = 0.0;
    unsigned int checksum = 0;
    std::vector<float> data;      // (Br, Bz) pairs, r-major
    bool valid() const { return n_r > 1 && n_z > 1 && !data.empty(); }
};

// Returns false and fills err on any failure: missing file, bad magic, wrong version,
// truncated payload, or checksum mismatch. Never partially loads.
bool LoadLut(const char* path, Lut& lut, char* err, std::size_t err_len);

// Same loader fed from memory, for callers that read through Godot's FileAccess inside
// an exported .pck archive (activity_log I-65).
bool LoadLutFromBytes(const unsigned char* data, std::size_t len, const char* source,
                      Lut& lut, char* err, std::size_t err_len);

// Bilinear sample of the baked field at a point in the hero magnet's LOCAL frame.
// Outside the baked domain it returns false so the caller can fall back to the
// analytic model rather than silently extrapolating.
bool SampleLut(const Lut& lut, const Vec3& local, Vec3& out_B);

// The core's moment after FS-16 modulation. Pure in (core, params); the host owns the
// clock. Exposed so the debug overlay can plot what the player is actually emitting.
double ModulatedMoment(const Core& core, const Params& p);

Vec3 FieldAt(const Core& core, const Params& p, const Vec3& x);

// Total field: core plus the admitted emitters. Exposed for the debug overlay and
// tests; the hot loop uses it internally.
Vec3 FieldAt(const Core& core, const Emitters* emitters, const Params& p,
             const Vec3& x);

// v0.3 (E-3): Total field at world point x including the core (and its LUT),
// admitted module/environmental emitters, and budgeted pairwise free PermanentMagnet
// bodies.
Vec3 FieldAt(const Core& core, const Emitters* emitters, const Bodies* bodies,
             const Latch* latch_states, const Params& p, const Vec3& x);

// Load a parameter sheet from a key=value file. Returns false and leaves p
// untouched on a parse error. Unknown keys are an error, not a warning — a typo in
// a tuning file must not silently keep the old value.
bool LoadParams(const char* path, Params& p, char* err, std::size_t err_len);

// Same parser, fed from memory, for callers that cannot use fopen. `source` is only
// used to label errors. The Godot build needs this: on iOS the sheet is inside the
// exported .pck, which only Godot's FileAccess can read (activity_log I-65).
bool LoadParamsFromText(const char* text, const char* source, Params& p, char* err,
                        std::size_t err_len);

// Solve the derived constants (R_phys, R_field, tau_max, m_sat, chi, falloff_comp,
// sigma) in-place from the authored geometry and force targets in p, following the
// derivation rules in docs/subsystems/parameters.md §3-4.
void FitParams(Params& p);

// PARAM-11: minimum body half-extent for the current impact speed and tick rate.
//   h_min = 0.45 * v_impact * dt / k_max
// The RULE is the artifact, not the number: v_impact rises when permanent magnets
// land, and dt halves at 120 Hz. See parameters.md §6.
double MinBodyHalfExtent(const Params& p, double dt);

}  // namespace mf

#endif  // MAGNETOFORCE_H
