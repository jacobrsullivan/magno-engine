// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// 0b.3 / TWIN-2 — solve the derived constants from the rules in
// docs/subsystems/parameters.md §3-4. Prints a parameter sheet fragment.
//
// This is the cheap in-repo version of the offline fit. Magpylib is not needed to
// invert two closed-form rules; TWIN-2 keeps its Phase 1 slot for the cases that
// genuinely need a field solver.
//
// Rules implemented:
//   PARAM-4  m_sat  = the moment at which |F| = F_max at r = R_latch
//   PARAM    chi    = set so saturation is reached at ~1.5 * R_latch
#include "magnetoforce/magnetoforce.h"

#include <cmath>
#include <cstdio>

using namespace mf;

static double mag(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// |grad |B|| along the radial direction, central difference.
static double gradBmag(const Core& c, const Params& p, double r) {
    const double h = 1e-6 * r;
    const double a = mag(FieldAt(c, p, Vec3{r + h, 0, 0}));
    const double b = mag(FieldAt(c, p, Vec3{r - h, 0, 0}));
    return std::fabs(a - b) / (2.0 * h);
}

int main() {
    Params p;
    Core c;
    c.moment = p.moment_max;

    const double V_ref = 2.7e-2;  // 0.3 m reference cube, parameters.md §2
    constexpr double kPi = 3.14159265358979323846;
    const double kMu0 = 4.0 * kPi * 1.0e-7;

    // PARAM-4: a saturated body at R_latch feels exactly F_max.
    //   F = grad(m . B) with m = m_sat * Bhat  ->  |F| = m_sat * |grad|B||
    const double gB = gradBmag(c, p, p.R_latch);
    const double m_sat = p.F_max / gB;

    // Saturation onset at 1.5 * R_latch:  chi * V * |B| / mu0 = m_sat
    const double r_onset = 1.5 * p.R_latch;
    const double B_onset = mag(FieldAt(c, p, Vec3{r_onset, 0, 0}));
    const double chi = m_sat * kMu0 / (V_ref * B_onset);

    std::printf("# fitted by tools/fit_params.cpp against moment_max = %.1f\n", p.moment_max);
    std::printf("#   |B| at R_latch      = %.6e T\n", mag(FieldAt(c, p, Vec3{p.R_latch, 0, 0})));
    std::printf("#   |grad|B|| at R_latch = %.6e T/m\n", gB);
    std::printf("#   saturation onset r  = %.3f m\n", r_onset);
    std::printf("m_sat         = %.6g\n", m_sat);
    std::printf("chi           = %.6g\n", chi);

    // FS-7b: solve the compensation exponent so the shaped profile follows r^-p
    // across [R_phys, R_field]. Physical falloff for induced ferro is NOT r^-4 --
    // it is measured here rather than assumed.
    Params meas = p;
    meas.m_sat = m_sat; meas.chi = chi; meas.falloff_comp = 0.0;
    auto Fmag = [&](const Params& pp, double r) {
        Vec3 x{r, 0, 0}; Material m = Material::Ferro; Vec3 vel{};
        double vol = V_ref, rad = 0.15;
        Bodies b; b.position=&x; b.velocity=&vel; b.material=&m;
        b.volume=&vol; b.radius=&rad; b.count=1;
        Vec3 F{}, T{}; bool s2=false, cl=false;
        Out o; o.force=&F; o.torque=&T; o.suppressed=&s2; o.clamped=&cl;
        MagnetoStep(1.0/60.0, c, pp, b, o);
        return mag(F);
    };
    const double f_lo = Fmag(meas, p.R_phys);
    const double f_hi = Fmag(meas, p.R_field);
    const double n_meas = std::log(f_lo / f_hi) / std::log(p.R_field / p.R_phys);
    const double comp = n_meas - p.falloff_p;
    std::printf("falloff_comp  = %.6g\n", comp);
    std::printf("#   measured physical exponent over [R_phys, R_field] = r^-%.2f\n", n_meas);
    std::printf("#   (docs assumed r^-4; induced ferro is far steeper -- activity_log I-6)\n");

    // Sanity: what force does a reference body actually feel across the band?
    std::printf("\n# resulting force profile (reference 0.3 m cube, 2 kg):\n");
    const double r_list[] = {0.76, 1.0, 1.125, 1.5, 2.0, 3.0, 4.0};
    Params fitted = p;
    fitted.m_sat = m_sat;
    fitted.chi = chi;
    fitted.falloff_comp = comp;
    for (double r : r_list) {
        Vec3 x{r, 0, 0};
        Material m = Material::Ferro;
        Vec3 vel{};
        double vol = V_ref, rad = 0.15;
        Bodies b;
        b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.count = 1;
        Vec3 F{}, T{}; bool s = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &s; o.clamped = &cl;
        MagnetoStep(1.0 / 60.0, c, fitted, b, o);
        std::printf("#   r=%.2f m  |F|=%8.3f N   a=%7.3f m/s^2 (%.2f g)%s\n",
                    r, mag(F), mag(F) / 2.0, mag(F) / 2.0 / 9.81, cl ? "  CLAMPED" : "");
    }
    // MAT-5 rule: a conductive ring entering at 3 m/s loses half its speed over 1 m.
    // Integrate inward through the real field and bisect on sigma — B varies over the
    // path, so a closed-form fit would be wrong.
    {
        const double m_ring = 2.5;      // ring shape, parameters.md 6a
        const double V_ring = 0.02;
        const double v_in = 3.0, target = 1.5, span = 1.0;
        auto speed_after = [&](double sigma) {
            Params q = fitted;
            q.sigma = sigma;
            double r = p.R_phys + span, v = v_in;
            const double dt2 = 1.0 / 2000.0;
            while (r > p.R_phys && v > 1e-6) {
                Vec3 x{r, 0, 0};
                const Vec3 B = FieldAt(c, q, x);
                const double B2 = B.x * B.x + B.y * B.y + B.z * B.z;
                const double a = q.sigma * V_ring * B2 * v / m_ring;   // drag only
                v -= a * dt2;
                r -= v * dt2;
            }
            return v;
        };
        double lo = 1.0e6, hi = 1.0e16;
        for (int it = 0; it < 80; ++it) {
            const double mid = std::sqrt(lo * hi);
            if (speed_after(mid) > target) lo = mid; else hi = mid;
        }
        const double sigma = std::sqrt(lo * hi);
        std::printf("sigma         = %.6g\n", sigma);
        std::printf("#   ring 3.00 m/s -> %.2f m/s over %.1f m (target %.2f)\n",
                    speed_after(sigma), span, target);
    }

    // Validate the design target: capture time from the field edge (parameters.md
    // Section 5 targets ~2 s at p = 2). Integrate the reference body inward.
    {
        const double m_body = 2.0;
        double r = p.R_field, v = 0.0, t = 0.0;
        const double dt = 1.0 / 600.0;
        while (r > p.R_latch && t < 60.0) {
            const double a = Fmag(fitted, r) / m_body;
            v += a * dt;
            r -= v * dt;
            t += dt;
        }
        std::printf("\n# capture time, R_field -> R_latch, reference body: %.2f s", t);
        std::printf("%s\n", (t < 60.0) ? "" : "  (NEVER ARRIVES)");
        std::printf("#   impact speed at R_latch: %.2f m/s\n", v);
    }
    return 0;
}
