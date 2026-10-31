// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// 0b.3 / TWIN-4 — clamp regression. Runs against the shipped parameter sheet so a
// retune that violates FS-4 fails the build rather than shipping (PARAM-10).
//
// TWIN-6 sibling: the loader must REFUSE a bad sheet loudly, not silently keep old
// values. That failure path is tested here, not just the happy one.
#include "magnetoforce/magnetoforce.h"
#include "harness.h"

#include <cstring>
#include <random>

using namespace mf;

static double mag(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

static const char* kSheet = "params/default.params";

int main() {
    char err[256] = {0};

    // 1. The shipped sheet loads.
    Params p;
    const bool ok = LoadParams(kSheet, p, err, sizeof(err));
    CHECK(ok, "shipped sheet failed to load: %s", err);
    if (!ok) return report("0b.3 clamp regression");

    // 2. Sheet self-consistency — the invariants the derivation rules imply.
    CHECK(p.R_latch < p.R_phys, "R_phys must sit outside R_latch (%g vs %g)",
          p.R_phys, p.R_latch);
    CHECK(p.R_phys < p.R_field, "R_phys must sit inside R_field");
    CHECK(p.R_latch < p.R_field, "R_latch must sit inside R_field");
    CHECK(p.delta > 0.0 && p.delta < p.r_core, "delta out of range: %g", p.delta);
    CHECK(p.F_max > 0.0 && p.tau_max > 0.0, "non-positive clamp");

    // 3. PARAM-4: a saturated body at R_latch feels ~F_max. If a retune breaks the
    //    coupling between m_sat and F_max, the clamp stops being a safety net and
    //    starts being the everyday limiter (PARAM-5).
    {
        Core c; c.moment = p.moment_max;
        Vec3 x{p.R_latch + 1e-3, 0, 0};
        Material m = Material::Ferro; Vec3 vel{};
        double vol = 2.7e-2, rad = 0.15;
        Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.count = 1;
        Vec3 F{}, T{}; bool s = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &s; o.clamped = &cl;
        MagnetoStep(1.0 / 60.0, c, p, b, o);
        const double ratio = mag(F) / p.F_max;
        CHECK(ratio > 0.8 && ratio <= 1.0,
              "force at R_latch is %.3f of F_max; PARAM-4 coupling is broken", ratio);
    }

    // 3b. PARAM-11/12/13: scale invariants and the body-size floor. These enforce
    //     parameters.md §6 so a retune cannot silently break the coupling between
    //     body size, impact speed and tick rate.
    {
        const double dt = 1.0 / 60.0;
        const double h_min = MinBodyHalfExtent(p, dt);
        CHECK(h_min > 0.0, "MinBodyHalfExtent returned %g", h_min);

        // PARAM-12: the core radius is fixed. Changing it is a decision, not a retune.
        CHECK(std::fabs(p.r_core - 0.5) < 1e-9,
              "r_core is %g, not the fixed 0.5 m (PARAM-12). Scaling the core kills "
              "ATT-4: mass ratio goes as r^3 and is unfeelable by a 2 m core.", p.r_core);

        // PARAM-13: field reach is absolute, not proportional to the core.
        CHECK(std::fabs((p.R_latch + p.field_reach) - p.R_field) < 1e-9,
              "R_field (%g) != R_latch + field_reach (%g). Reach must stay absolute; "
              "scaling it with the core drives impact speed up as sqrt(reach).",
              p.R_field, p.R_latch + p.field_reach);

        // PARAM-11: every shipping shape must clear the floor. The reference cube is
        // the only one sized so far (PARAM-Q2); the rest join this list as they land.
        // PARAM-11 is retained as a SANITY bound only. It was falsified as a design
        // rule by the 0d slice: it predicts larger bodies give more margin, and the
        // measured opposite holds once packing dominates (activity_log I-23). The
        // check is therefore reported, not enforced, until a pile-aware bound exists.
        // PARAM-15: the advisory floor applies to a shape's SHORTEST half-extent.
        // The pile argument falsified PARAM-11, but the single-body sampling argument
        // still bites on THIN shapes — a 0.10 m plate would overlap ~90% of its own
        // thickness. All five authored shapes are checked here (PARAM-Q2).
        struct Shape { const char* name; double shortest_half_extent; };
        const Shape shapes[] = {
            {"cube 0.30",  0.15},
            {"slab 0.60x0.60x0.30", 0.15},
            {"rod 0.30x0.30x0.90",  0.15},
            {"ball r0.20", 0.20},
            {"ring 0.50 outer, 0.30 section", 0.15},
        };
        double thinnest = 1e9;
        for (const Shape& sh : shapes) {
            CHECK(sh.shortest_half_extent > 0.0, "shape '%s' has no extent", sh.name);
            if (sh.shortest_half_extent < thinnest) thinnest = sh.shortest_half_extent;
        }
        // Advisory: report the margin rather than failing, since the floor is not a
        // validated bound. A thin shape slipping in is what this is watching for.
        std::printf("      PARAM-15: thinnest shape half-extent %.3f m | single-body "
                    "floor %.4f m | %d shapes authored\n",
                    thinnest, h_min, (int)(sizeof(shapes) / sizeof(shapes[0])));
        std::printf("      PARAM-11 floor: half-extent >= %.4f m (min cube side %.3f m)\n",
                    h_min, 2.0 * h_min);
    }

    // 4. The clamp holds against the shipped sheet, at full strength, everywhere.
    {
        std::mt19937 rng(7u);
        std::uniform_real_distribution<double> u(-1.0, 1.0);
        std::uniform_real_distribution<double> pos(0.0, 1.0);
        int violations = 0;
        for (int i = 0; i < 50000; ++i) {
            Core c; c.moment = (u(rng) < 0 ? -1 : 1) * p.moment_max;
            const double t = pos(rng);
            const double r = p.delta * 0.1 + t * t * (p.R_field + 0.5);
            Vec3 x{r, 0, 0};
            Material m = Material::Ferro; Vec3 vel{};
            double vol = 0.0001 + pos(rng) * 0.05;
            double rad = 0.02 + pos(rng) * 0.4;
            Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
            b.volume = &vol; b.radius = &rad; b.count = 1;
            Vec3 F{}, T{}; bool s = false, cl = false;
            Out o; o.force = &F; o.torque = &T; o.suppressed = &s; o.clamped = &cl;
            MagnetoStep(1.0 / 60.0, c, p, b, o);
            if (mag(F) > p.F_max * (1.0 + 1e-9)) ++violations;
            if (mag(T) > p.tau_max * (1.0 + 1e-9)) ++violations;
        }
        CHECK(violations == 0, "%d clamp violations against the shipped sheet",
              violations);
    }

    // 5. Loader refuses a bad sheet rather than silently keeping old values.
    {
        Params before = p;
        Params q = p;
        char e[256] = {0};
        CHECK(!LoadParams("params/does-not-exist.params", q, e, sizeof(e)),
              "loader accepted a missing file");
        CHECK(e[0] != '\0', "loader failed silently on a missing file");

        std::FILE* f = std::fopen("build/bad.params", "w");
        std::fprintf(f, "F_max = 50.0\nnot_a_real_key = 1.0\n");
        std::fclose(f);
        q = before;
        CHECK(!LoadParams("build/bad.params", q, e, sizeof(e)),
              "loader accepted an unknown key");
        CHECK(q.F_max == before.F_max,
              "loader partially applied a rejected sheet (F_max now %g)", q.F_max);

        f = std::fopen("build/bad2.params", "w");
        std::fprintf(f, "F_max = banana\n");
        std::fclose(f);
        q = before;
        CHECK(!LoadParams("build/bad2.params", q, e, sizeof(e)),
              "loader accepted a non-numeric value");
    }

    std::printf("      sheet: F_max=%.1f tau_max=%.1f R_phys=%.3f comp=%.3f moment=%.0f\n",
                p.F_max, p.tau_max, p.R_phys, p.falloff_comp, p.moment_max);
    return report("0b.3 clamp regression");
}
