// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// 0b.2 — randomised soak. This is the test that retires the MODEL half of R-1:
// it proves MagnetoStep cannot emit a force the contact solver could not absorb.
// It does NOT prove Jolt survives those forces — that is 0c.3 on device.
#include "magnetoforce/magnetoforce.h"
#include "harness.h"

#include <random>

using namespace mf;

static double mag(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
static bool finite(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

int main() {
    Params p;
    // Fixed seed: a soak that cannot be reproduced is not a regression test.
    std::mt19937 rng(20260822u);
    std::uniform_real_distribution<double> u(-1.0, 1.0);
    std::uniform_real_distribution<double> pos(0.0, 1.0);

    const int kIters = 200000;
    int suppressed_count = 0, clamped_count = 0, active_count = 0, torque_active = 0;
    double worst_F = 0.0, worst_T = 0.0;

    for (int i = 0; i < kIters; ++i) {
        Core c;
        c.position = Vec3{u(rng) * 5.0, u(rng) * 5.0, u(rng) * 5.0};
        Vec3 ax{u(rng), u(rng), u(rng)};
        double an = mag(ax);
        if (an < 1e-6) { ax = Vec3{0, 1, 0}; an = 1.0; }
        c.axis = Vec3{ax.x / an, ax.y / an, ax.z / an};
        // Player strength across a wide range, both polarities, including absurd
        // values a designer might type by accident.
        c.moment = u(rng) * 200.0;

        // Sample radius biased hard toward the dangerous near band.
        const double t = pos(rng);
        const double r = p.delta * 0.1 + t * t * (p.R_field + 0.5);
        Vec3 dir{u(rng), u(rng), u(rng)};
        double dn = mag(dir);
        if (dn < 1e-6) { dir = Vec3{1, 0, 0}; dn = 1.0; }
        Vec3 x{c.position.x + dir.x / dn * r,
               c.position.y + dir.y / dn * r,
               c.position.z + dir.z / dn * r};

        // Half ferro, half permanent magnet. The permanent-magnet half is what
        // finally exercises tau_max: induced ferro produces zero torque by
        // construction (MAT-4c), so 0b never tested the torque clamp at all.
        const bool is_pm = (i % 2) == 1;
        Material m = is_pm ? Material::PermanentMagnet : Material::Ferro;
        Vec3 pm_moment{u(rng) * 5.0e6, u(rng) * 5.0e6, u(rng) * 5.0e6};
        Vec3 vel{u(rng) * 20.0, u(rng) * 20.0, u(rng) * 20.0};
        double vol = 0.0001 + pos(rng) * 0.05;
        double rad = 0.02 + pos(rng) * 0.4;

        Bodies b;
        b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.count = 1;
        b.moment = &pm_moment;
        Vec3 F{}, T{}; bool sup = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &sup; o.clamped = &cl;

        MagnetoStep(1.0 / 60.0, c, p, b, o);

        CHECK(finite(F), "non-finite force at r=%g moment=%g", r, c.moment);
        CHECK(finite(T), "non-finite torque at r=%g moment=%g", r, c.moment);
        const double fm = mag(F), tm = mag(T);
        // FS-4: the clamp is an invariant, not a suggestion.
        CHECK(fm <= p.F_max * (1.0 + 1e-9), "force above clamp: %g > %g (r=%g)",
              fm, p.F_max, r);
        CHECK(tm <= p.tau_max * (1.0 + 1e-9), "torque above clamp: %g > %g (r=%g)",
              tm, p.tau_max, r);
        if (fm > worst_F) worst_F = fm;
        if (tm > worst_T) worst_T = tm;
        if (sup) ++suppressed_count;
        if (cl) ++clamped_count;
        if (fm > 0.0) ++active_count;
        if (tm > 0.0) ++torque_active;
    }

    // FS-7: no visible force discontinuity when crossing R_near.
    {
        Core c;
        Material m = Material::Ferro; Vec3 vel{};
        double vol = 0.008, rad = 0.15;
        auto f_at = [&](double r) {
            Vec3 x{r, 0, 0};
            Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
            b.volume = &vol; b.radius = &rad; b.count = 1;
            Vec3 F{}, T{}; bool s = false, cl = false;
            Out o; o.force = &F; o.torque = &T; o.suppressed = &s; o.clamped = &cl;
            MagnetoStep(1.0 / 60.0, c, p, b, o);
            return mag(F);
        };
        const double eps = 1e-4;
        const double lo = f_at(p.R_near - eps);
        const double hi = f_at(p.R_near + eps);
        const double rel = std::fabs(hi - lo) / std::fmax(lo, 1e-30);
        CHECK(rel < 1e-3, "force discontinuity at R_near: %g -> %g (rel %g)",
              lo, hi, rel);

        // And no jump anywhere across the live band.
        double prev = f_at(p.R_latch + 1e-3);
        for (double r = p.R_latch + 1e-3; r <= p.R_field; r += 0.01) {
            const double f = f_at(r);
            const double jump = std::fabs(f - prev) / std::fmax(prev, 1e-30);
            CHECK(jump < 0.10, "force jump %.1f%% at r=%.3f (%g -> %g)",
                  jump * 100.0, r, prev, f);
            prev = f;
        }
    }

    std::printf("      soak: %d iters | active %d | suppressed %d | clamp hits %d (%.2f%% of active)\n",
                kIters, active_count, suppressed_count, clamped_count,
                100.0 * clamped_count / (active_count ? active_count : 1));
    std::printf("      worst |F| = %.3f N (cap %.1f) | worst |tau| = %.3f N.m (cap %.1f)\n",
                worst_F, p.F_max, worst_T, p.tau_max);
    std::printf("      bodies with non-zero torque: %d (permanent magnets) "
                "-- tau_max now validated (PARAM-Q4)\n", torque_active);
    CHECK(torque_active > 0, "no torque anywhere: permanent magnets are not being "
                             "exercised, so tau_max is still unvalidated");
    return report("0b.2 soak");
}
