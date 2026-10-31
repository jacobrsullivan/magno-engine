// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magnetoforce/magnetoforce.h"

#include <algorithm>
#include <cmath>

namespace mf {
namespace {

constexpr double kMu0Over4Pi = 1.0e-7;  // mu_0 / 4pi, exact by definition of mu_0

inline Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 scale(const Vec3& a, double s)    { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double norm(const Vec3& a) { return std::sqrt(dot(a, a)); }

// Clamp a vector's magnitude. Reports whether it bit.
inline Vec3 clampMag(const Vec3& v, double limit, bool* hit) {
    const double n = norm(v);
    if (n <= limit || n == 0.0) return v;
    if (hit) *hit = true;
    return scale(v, limit / n);
}

// Field of a single magnetic charge (pole), Coulomb form.
inline Vec3 poleField(const Vec3& x, const Vec3& pole, double q, double r_floor) {
    Vec3 d = sub(x, pole);
    double r = norm(d);
    // FS-3: never evaluate at the mathematical origin.
    if (r < r_floor) r = r_floor;
    const double inv_r3 = 1.0 / (r * r * r);
    return scale(d, kMu0Over4Pi * q * inv_r3);
}

}  // namespace

// PARAM-11. Overlap is a sampling artifact: a body arriving at v overlaps by roughly
// half a step of travel regardless of its size. Past ~50% of its own half-extent the
// contact solver can resolve the wrong way and push it through instead of out.
double MinBodyHalfExtent(const Params& p, double dt) {
    if (p.overlap_k_max <= 0.0) return 0.0;
    return 0.45 * p.v_impact_max * dt / p.overlap_k_max;
}

// FS-16. Pulse is a one-shot envelope — fast attack, exponential decay — which is what
// makes "throw" a discrete verb rather than a strength ramp. AC is a bounded sinusoid
// for "spin-up". Both only shape the magnitude; polarity and axis are untouched.
double ModulatedMoment(const Core& core, const Params& p) {
    switch (core.mode) {
        case Mode::DC:
            return core.moment;

        case Mode::Pulse: {
            const double t = core.time_s;
            if (t < 0.0) return core.moment;
            const double tau = (core.pulse_tau_s > 1e-6) ? core.pulse_tau_s : 1e-6;
            // t/tau * e^(1 - t/tau) peaks at exactly 1.0 when t == tau, so pulse_gain
            // is the honest peak multiplier rather than an approximate one.
            const double u = t / tau;
            return core.moment * (1.0 + (p.pulse_gain - 1.0) * u * std::exp(1.0 - u));
        }

        case Mode::AC: {
            // FS-17: clamp before use, so an out-of-range authored value is bounded
            // rather than aliasing against the fixed 60 Hz step.
            double f = core.ac_freq_hz;
            if (f > p.ac_freq_max) f = p.ac_freq_max;
            if (f < 0.0) f = 0.0;
            return core.moment * std::sin(2.0 * M_PI * f * core.time_s);
        }
    }
    return core.moment;
}

// Two-pole source (FS-6, FS-7c). Poles sit on the sphere surface at +/- r_core along
// the axis, so the pole separation is 2*r_core and the pole strength follows from
// |m| = q * separation.
// Returns the PHYSICAL field. The designer falloff exponent is applied to force
// magnitude in MagnetoStep, not here — rescaling B leaves B continuous but makes its
// gradient discontinuous, which showed up as a 47% force jump at R_near in the 0b.2
// soak. See activity_log I-4.
Vec3 FieldAt(const Core& core, const Params& p, const Vec3& x) {
    const double sep = 2.0 * p.r_core;
    // FS-16: everything downstream sees the MODULATED moment, so pulse and AC need no
    // special handling anywhere else in the solver.
    const double q = ModulatedMoment(core, p) / sep;  // signed: polarity rides on it

    const Vec3 north = add(core.position, scale(core.axis, p.r_core));
    const Vec3 south = sub(core.position, scale(core.axis, p.r_core));

    // Floor each pole distance so a body sitting on the surface cannot diverge.
    const double r_floor = p.delta;

    Vec3 b = poleField(x, north, q, r_floor);
    Vec3 s = poleField(x, south, -q, r_floor);
    b = add(b, s);

    return b;
}

namespace {

// ATT-1..ATT-9. Runs after forces are known, which is also where the host runs it
// relative to the contact solve (tick step 5).
void StepLatch(const Core& core, const Params& p, const Bodies& bodies, Out& out,
               LatchIO& L) {
    const double latch_force_min = p.F_max * p.latch_force_frac;
    const double field_frac =
        (p.moment_max > 0.0) ? std::fabs(core.moment) / p.moment_max : 0.0;
    const bool field_collapsed = field_frac < p.break_field_frac;  // ATT-7

    for (std::size_t i = 0; i < bodies.count; ++i) {
        if (L.latch_event) L.latch_event[i] = 0;
        if (L.break_event) L.break_event[i] = 0;

        const bool touching = bodies.contacting ? (bodies.contacting[i] != 0) : false;
        const double impulse = L.impulse ? L.impulse[i] : 0.0;
        const double r = norm(sub(bodies.position[i], core.position));
        const double fmag = norm(out.force[i]);
        Latch st = L.state[i];
        const Latch prev = st;

        switch (st) {
            case Latch::Free:
                if (r <= p.R_field) st = Latch::Captured;
                break;

            case Latch::Captured:
                if (r > p.R_field)      st = Latch::Free;
                else if (touching)      st = Latch::Contacting;
                break;

            case Latch::Contacting:
                if (!touching) {
                    // ATT-9: only demote after the dwell, so a body skipping across
                    // the surface does not flutter between states.
                    if (L.dwell[i] >= p.latch_dwell_ticks) st = Latch::Captured;
                } else if (L.dwell[i] >= p.latch_dwell_ticks &&
                           fmag >= latch_force_min && !field_collapsed) {
                    // ATT-3: sustained contact AND attraction above threshold. Both.
                    st = Latch::Latched;
                    if (L.latch_event) L.latch_event[i] = 1;
                }
                break;

            case Latch::Latched:
                // ATT-7: field drop or an impulse above break force. Deterministic —
                // no stochastic term anywhere in this predicate (ATT-8).
                if (field_collapsed || impulse > p.break_impulse) {
                    st = Latch::Released;
                    if (L.break_event) L.break_event[i] = 1;
                }
                break;

            case Latch::Released:
                if (L.dwell[i] >= p.latch_dwell_ticks) {
                    st = (r <= p.R_field) ? Latch::Captured : Latch::Free;
                }
                break;
        }

        if (st == prev) {
            L.dwell[i] += 1;
        } else {
            L.state[i] = st;
            L.dwell[i] = 0;
        }
    }
}

}  // namespace

// Core plus admitted emitters. An emitter is just another two-pole source, so this
// reuses the same evaluation rather than introducing a second field model.
Vec3 FieldAt(const Core& core, const Emitters* emitters, const Params& p,
             const Vec3& x) {
    Vec3 b = FieldAt(core, p, x);
    if (emitters == nullptr || emitters->items == nullptr) return b;
    const std::size_t admitted =
        (p.emitter_max < 0) ? 0
                            : std::min(emitters->count, (std::size_t)p.emitter_max);
    for (std::size_t e = 0; e < admitted; ++e) {
        const Emitter& em = emitters->items[e];
        if (em.moment == 0.0) continue;
        Core sub;
        sub.position = em.position;
        sub.axis = em.axis;
        sub.moment = em.moment;
        b = add(b, FieldAt(sub, p, x));
    }
    return b;
}

void MagnetoStep(double dt, const Core& core, const Params& p,
                 const Bodies& bodies, Out& out, LatchIO* latch,
                 const Emitters* emitters) {
    (void)dt;  // quasi-static: force depends on pose, not on the step length.

    // FS-13/FS-14: admit up to the cap, in the order given (FS-15 — stable, so the
    // same clump always yields the same active set). Overflow is COUNTED, not dropped
    // quietly; the host surfaces it and keeps those modules as collision mass only.
    const std::size_t supplied = (emitters != nullptr) ? emitters->count : 0;
    const std::size_t admitted =
        (p.emitter_max < 0) ? 0 : std::min(supplied, (std::size_t)p.emitter_max);
    out.emitters_active = (int)admitted;
    out.emitters_culled = (int)(supplied - admitted);

    for (std::size_t i = 0; i < bodies.count; ++i) {
        out.force[i] = Vec3{};
        out.torque[i] = Vec3{};
        if (out.suppressed) out.suppressed[i] = false;
        if (out.clamped) out.clamped[i] = false;

        const Material mat = bodies.material[i];
        // MAT-8: inert bodies early-out at zero cost.
        if (mat == Material::Inert) continue;
        if (mat == Material::PermanentMagnet && bodies.moment == nullptr) continue;

        const Vec3 x = bodies.position[i];
        const Vec3 d = sub(x, core.position);
        const double r = norm(d);

        // Outside the designer radius: no force at all (FS-10 sibling; keeps the
        // field bounded in space as well as magnitude).
        if (r > p.R_field) continue;

        // FS-5, correctly: the field stops only once a CONSTRAINT actually owns the
        // body — i.e. once it is Latched. Suppressing on radius alone (the 0b
        // approximation) starved contacting bodies of the attraction they need to
        // reach the latch threshold, and left a hard force cliff at R_latch with
        // nothing on the other side to absorb them (activity_log I-9, I-18).
        const bool is_latched =
            latch && latch->state && latch->state[i] == Latch::Latched;
        if (is_latched) {
            if (out.suppressed) out.suppressed[i] = true;
            continue;  // ATT-2: the constraint owns it, MagnetoForce applies nothing
        }

        // FS-3: evaluate at an effective radius, never the mathematical origin.
        const double r_eff = std::fmax(r, p.r_core + bodies.radius[i] - p.delta);
        const Vec3 x_eff = (r > 0.0) ? add(core.position, scale(d, r_eff / r)) : x;

        const Vec3 B = FieldAt(core, emitters, p, x_eff);
        const double Bmag = norm(B);
        if (!(Bmag > 0.0)) continue;

        // MAT-5: conductive. Induced currents oppose motion THROUGH the field, so the
        // force is velocity-dependent drag with no attraction term at all. A copper
        // ring is never pulled in; it only resists crossing field lines.
        //   F = sigma (v x B) x B = -sigma |B|^2 v_perp
        // Note the sign: the cross-product form carries NO leading minus (MAT-4b).
        if (mat == Material::Conductive) {
            const Vec3 v = bodies.velocity[i];
            const Vec3 bhat = scale(B, 1.0 / Bmag);
            const Vec3 v_par = scale(bhat, dot(v, bhat));
            const Vec3 v_perp = sub(v, v_par);
            Vec3 F = scale(v_perp, -p.sigma * bodies.volume[i] * Bmag * Bmag);
            bool hit = false;
            F = clampMag(F, p.F_max, &hit);
            if (out.clamped) out.clamped[i] = hit;
            out.force[i] = F;
            continue;   // no torque: an isotropic conductor has no preferred axis
        }

        // MAT-7: diamagnetic. Weak force DOWN the gradient of B^2 — subtle push-off,
        // the mirror of ferro's up-gradient pull.
        if (mat == Material::Diamagnetic) {
            const double h = 1.0e-3 * std::fmax(r_eff, p.delta);
            Vec3 g{};
            const Vec3 ax[3] = {{h, 0, 0}, {0, h, 0}, {0, 0, h}};
            double* gc[3] = {&g.x, &g.y, &g.z};
            for (int k = 0; k < 3; ++k) {
                const Vec3 bp = FieldAt(core, emitters, p, add(x_eff, ax[k]));
                const Vec3 bm = FieldAt(core, emitters, p, sub(x_eff, ax[k]));
                *gc[k] = (dot(bp, bp) - dot(bm, bm)) / (2.0 * h);
            }
            Vec3 F = scale(g, -p.dia_gain * bodies.volume[i]);
            bool hit = false;
            F = clampMag(F, p.F_max, &hit);
            if (out.clamped) out.clamped[i] = hit;
            out.force[i] = F;
            continue;   // no alignment torque
        }

        Vec3 m_vec;
        if (mat == Material::PermanentMagnet) {
            // MAT-6: a FIXED moment carried by the body, not induced. Because it does
            // not follow B, the body can be repelled as well as attracted, and
            // tau = m x B is genuinely non-zero — unlike ferro (MAT-4c).
            m_vec = bodies.moment[i];
            const double mm = norm(m_vec);
            if (!(mm > 0.0)) continue;
            // Saturation still caps the magnitude so one authored magnet cannot
            // out-shout the clamp budget.
            if (mm > p.m_sat) m_vec = scale(m_vec, p.m_sat / mm);
        } else {
            // MAT-3/MAT-4: induced moment along B, clamped by saturation.
            //   m = clamp(chi * V * B / mu0, m_sat)
            const double kMu0 = 4.0 * M_PI * 1.0e-7;
            double m_scalar = p.chi * bodies.volume[i] * Bmag / kMu0;
            if (m_scalar > p.m_sat) m_scalar = p.m_sat;
            m_vec = scale(B, m_scalar / Bmag);
        }

        // MAT-2: F = grad(m . B), one sample at the body origin, m held frozen.
        // Central differences; step tied to r_eff so it stays well-conditioned near
        // contact. Analytic gradient is a 0c optimisation if profiling asks.
        const double h = 1.0e-3 * std::fmax(r_eff, p.delta);
        Vec3 F{};
        {
            const Vec3 ax[3] = {{h, 0, 0}, {0, h, 0}, {0, 0, h}};
            double* Fc[3] = {&F.x, &F.y, &F.z};
            for (int k = 0; k < 3; ++k) {
                const Vec3 bp = FieldAt(core, emitters, p, add(x_eff, ax[k]));
                const Vec3 bm = FieldAt(core, emitters, p, sub(x_eff, ax[k]));
                *Fc[k] = (dot(m_vec, bp) - dot(m_vec, bm)) / (2.0 * h);
            }
        }
        // FS-7b: designer falloff. Shape the MAGNITUDE beyond R_phys, leaving
        // direction physical. The factor is exactly 1 at R_phys, so FS-7 continuity
        // holds by construction.
        double shape = 1.0;
        if (r > p.R_phys && p.falloff_comp != 0.0) {
            shape = std::pow(r / p.R_phys, p.falloff_comp);
        }
        F = scale(F, p.gain_attract * shape);

        // tau = m x B (MAT/PR-10 alignment term).
        Vec3 T = scale(cross(m_vec, B), p.gain_align);

        // FS-4: clamp below contact-solver authority.
        bool hit = false;
        F = clampMag(F, p.F_max, &hit);
        T = clampMag(T, p.tau_max, &hit);
        if (out.clamped) out.clamped[i] = hit;

        out.force[i] = F;
        out.torque[i] = T;
    }

    if (latch && latch->state && latch->dwell) StepLatch(core, p, bodies, out, *latch);
}

}  // namespace mf
