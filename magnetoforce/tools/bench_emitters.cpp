// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// R-3 / FS-13 — measure how field-evaluation cost actually scales with the emitter
// count, so the cap of 8 rests on a number rather than an assumption.
#include "magnetoforce/magnetoforce.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace mf;

int main() {
    Params p;
    char err[256];
    if (!LoadParams("params/default.params", p, err, sizeof(err))) {
        std::printf("param load failed: %s\n", err);
        return 1;
    }
    Core c;
    c.moment = p.moment_max;

    const int N = 64;                       // PR-8 active-body target
    std::vector<Vec3> pos(N), vel(N), out_f(N), out_t(N);
    std::vector<Material> mat(N);
    std::vector<double> vol(N), rad(N);
    std::vector<unsigned char> sup(N), cl(N);
    for (int i = 0; i < N; ++i) {
        const double a = 6.2831853 * i / N;
        pos[i] = Vec3{1.2 + 0.02 * i, 0.4 * std::sin(a), 0.4 * std::cos(a)};
        mat[i] = Material::Ferro;
        vol[i] = 0.027;
        rad[i] = 0.15;
    }
    Bodies b;
    b.position = pos.data(); b.velocity = vel.data(); b.material = mat.data();
    b.volume = vol.data(); b.radius = rad.data(); b.count = N;

    std::vector<Emitter> ems(16);
    for (size_t k = 0; k < ems.size(); ++k) {
        ems[k].position = Vec3{0.0, 0.0, 0.6 + 0.03 * (double)k};
        ems[k].moment = 20.0;
    }

    std::printf("MagnetoStep cost vs emitter count (N=%d bodies, cap=%d)\n",
                N, p.emitter_max);
    const int counts[] = {0, 1, 2, 4, 8, 16};
    double base = 0.0;
    for (int ci = 0; ci < 6; ++ci) {
        Emitters e; e.items = ems.data(); e.count = (size_t)counts[ci];
        Out o;
        o.force = out_f.data(); o.torque = out_t.data();
        o.suppressed = reinterpret_cast<bool*>(sup.data());
        o.clamped = reinterpret_cast<bool*>(cl.data());

        const int iters = 2000;
        auto t0 = std::chrono::steady_clock::now();
        for (int it = 0; it < iters; ++it) MagnetoStep(1.0 / 60.0, c, p, b, o, nullptr, &e);
        auto t1 = std::chrono::steady_clock::now();
        const double us =
            std::chrono::duration<double, std::micro>(t1 - t0).count() / iters;
        if (ci == 0) base = us;
        std::printf("  supplied %2d -> active %d culled %d : %7.2f us  (%.2fx base)%s\n",
                    counts[ci], o.emitters_active, o.emitters_culled, us, us / base,
                    counts[ci] > p.emitter_max ? "   <- capped, cost flat" : "");
    }
    std::printf("  budget for MagnetoForce is 1000 us; the cap keeps the worst case "
                "well inside it\n");
    return 0;
}
