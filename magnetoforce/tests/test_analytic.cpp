// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// 0b.1 — analytic sanity. Direction, falloff, symmetry. A handful of cases, no more.
#include "magnetoforce/magnetoforce.h"
#include "harness.h"

using namespace mf;

static double mag(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
static double dot3(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// One ferro body at position x. Returns its force.
static Vec3 forceOn(const Core& c, const Params& p, Vec3 x, double vol = 0.027,
                    double rad = 0.15) {
    Material m = Material::Ferro;
    Vec3 vel{};
    Bodies b;
    b.position = &x; b.velocity = &vel; b.material = &m;
    b.volume = &vol; b.radius = &rad; b.count = 1;
    Vec3 F{}, T{}; bool sup = false, cl = false;
    Out o; o.force = &F; o.torque = &T; o.suppressed = &sup; o.clamped = &cl;
    MagnetoStep(1.0 / 60.0, c, p, b, o);
    return F;
}

int main() {
    Params p;
    Core c;  // at origin, axis +y, moment 10

    // 1. Ferro is attracted: force points back toward the core, on both sides and
    //    on- and off-axis. This is the sharpest single test that signs are right.
    {
        const Vec3 pts[] = {{2.0, 0, 0}, {-2.0, 0, 0}, {0, 2.0, 0},
                            {0, -2.0, 0}, {1.2, 1.2, 0}, {0, 0, 2.0}};
        for (const Vec3& x : pts) {
            const Vec3 F = forceOn(c, p, x);
            const double radial = (F.x * x.x + F.y * x.y + F.z * x.z) / mag(x);
            CHECK(radial < 0.0, "ferro not attracted at (%.2f,%.2f,%.2f): radial=%g",
                  x.x, x.y, x.z, radial);
        }
    }

    // 2. Reversing polarity must NOT fling ferro (MAT-4). Same magnitude, same sign.
    {
        const Vec3 x{2.0, 0, 0};
        const Vec3 Fa = forceOn(c, p, x);
        Core rev = c; rev.moment = -c.moment;
        const Vec3 Fb = forceOn(rev, p, x);
        CHECK(Fb.x < 0.0, "reversed polarity flung ferro: Fx=%g", Fb.x);
        CHECK(std::fabs(mag(Fa) - mag(Fb)) < 1e-9 * std::fmax(1.0, mag(Fa)),
              "reversal changed magnitude: %g vs %g", mag(Fa), mag(Fb));
    }

    // 3. Force falls off with distance, monotonically, across the whole live range.
    {
        double prev = 1e300;
        for (double r = 0.8; r <= 4.0; r += 0.1) {
            const double f = mag(forceOn(c, p, Vec3{r, 0, 0}));
            CHECK(f <= prev + 1e-12, "force rose with distance at r=%.2f (%g > %g)",
                  r, f, prev);
            prev = f;
        }
    }

    // 4. Axial symmetry: the field is symmetric about the core axis (+y), so two
    //    points related by rotation about y must see equal force magnitude.
    {
        const double a = mag(forceOn(c, p, Vec3{1.5, 0.4, 0.0}));
        const double b = mag(forceOn(c, p, Vec3{0.0, 0.4, 1.5}));
        CHECK(std::fabs(a - b) < 1e-9 * std::fmax(1.0, a),
              "axial symmetry broken: %g vs %g", a, b);
    }

    // 5. Outside R_field: exactly zero.
    {
        const Vec3 F = forceOn(c, p, Vec3{p.R_field + 0.1, 0, 0});
        CHECK(mag(F) == 0.0, "force outside R_field: %g", mag(F));
    }

    // 6. FS-5, corrected: a body inside R_latch that is NOT latched still gets
    //    force. Suppression happens when a CONSTRAINT owns it, not on radius alone.
    //    The old radius-only rule starved contacting bodies of the attraction they
    //    needed to reach the latch threshold (activity_log I-9, I-18).
    {
        Vec3 x{p.R_latch * 0.9, 0, 0}; Material m = Material::Ferro; Vec3 vel{};
        double vol = 0.027, rad = 0.15;
        unsigned char touching = 1;
        Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.contacting = &touching; b.count = 1;
        Vec3 F{}, T{}; bool sup = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &sup; o.clamped = &cl;

        // (a) not latched -> force still applied, and clamped below F_max.
        Latch st = Latch::Contacting; int dwell = 0;
        unsigned char le = 0, be = 0;
        LatchIO L; L.state = &st; L.dwell = &dwell;
        L.latch_event = &le; L.break_event = &be;
        MagnetoStep(1.0 / 60.0, c, p, b, o, &L);
        CHECK(mag(F) > 0.0, "non-latched body inside R_latch got no force");
        CHECK(mag(F) <= p.F_max * (1.0 + 1e-9), "force above clamp: %g", mag(F));

        // (b) latched -> zero force, flagged suppressed (ATT-2).
        st = Latch::Latched; dwell = 100;
        MagnetoStep(1.0 / 60.0, c, p, b, o, &L);
        CHECK(sup, "latched body not marked suppressed");
        CHECK(mag(F) == 0.0, "force applied to a latched body: %g", mag(F));
    }

    // 6b. ATT-3: latch needs sustained contact AND attraction above threshold.
    {
        Vec3 x{p.R_latch + 0.02, 0, 0}; Material m = Material::Ferro; Vec3 vel{};
        double vol = 0.027, rad = 0.15;
        unsigned char touching = 1;
        Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.contacting = &touching; b.count = 1;
        Vec3 F{}, T{}; bool sup = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &sup; o.clamped = &cl;
        Latch st = Latch::Contacting; int dwell = 0;
        unsigned char le = 0, be = 0;
        LatchIO L; L.state = &st; L.dwell = &dwell;
        L.latch_event = &le; L.break_event = &be;

        // Before the dwell elapses it must NOT latch (ATT-9).
        for (int k = 0; k < p.latch_dwell_ticks; ++k) {
            MagnetoStep(1.0 / 60.0, c, p, b, o, &L);
            CHECK(st == Latch::Contacting, "latched before the dwell elapsed (k=%d)", k);
        }
        // On the next tick, with contact sustained, it latches and raises the event.
        MagnetoStep(1.0 / 60.0, c, p, b, o, &L);
        CHECK(st == Latch::Latched, "did not latch after sustained contact");
        CHECK(le == 1, "latch event not raised");

        // ATT-7: collapsing the field breaks it, deterministically.
        Core weak = c; weak.moment = c.moment * 0.01;
        MagnetoStep(1.0 / 60.0, weak, p, b, o, &L);
        CHECK(st == Latch::Released, "field collapse did not break the latch");
        CHECK(be == 1, "break event not raised");
    }

    // 7. Inert takes zero force (MAT-8).
    {
        Vec3 x{2.0, 0, 0}; Material m = Material::Inert; Vec3 vel{};
        double vol = 0.027, rad = 0.15;
        Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.count = 1;
        Vec3 F{}, T{}; bool sup = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &sup; o.clamped = &cl;
        MagnetoStep(1.0 / 60.0, c, p, b, o);
        CHECK(mag(F) == 0.0, "inert body took force: %g", mag(F));
    }

    // 8. Purity: same inputs, same outputs (architecture.md §6).
    {
        const Vec3 a = forceOn(c, p, Vec3{1.7, 0.3, -0.2});
        const Vec3 b = forceOn(c, p, Vec3{1.7, 0.3, -0.2});
        CHECK(a.x == b.x && a.y == b.y && a.z == b.z, "MagnetoStep is not pure");
    }

    // ---- Phase 1: permanent magnets (MAT-6, PR-10) ----

    // 9. A permanent magnet aligned WITH the field is attracted; anti-aligned is
    //    repelled. This is the behaviour ferro cannot have (MAT-4) and is the whole
    //    point of the class.
    {
        Vec3 x{1.6, 0, 0};
        Material m = Material::PermanentMagnet;
        Vec3 vel{}; double vol = 0.027, rad = 0.15;
        auto run = [&](Vec3 moment) {
            Vec3 mm = moment;
            Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
            b.volume = &vol; b.radius = &rad; b.moment = &mm; b.count = 1;
            Vec3 F{}, T{}; bool s2 = false, cl = false;
            Out o; o.force = &F; o.torque = &T; o.suppressed = &s2; o.clamped = &cl;
            MagnetoStep(1.0 / 60.0, c, p, b, o);
            return F;
        };
        // Sample B at the test point to build aligned / anti-aligned moments.
        const Vec3 B = FieldAt(c, p, x);
        const double bn = mag(B);
        CHECK(bn > 0.0, "no field at the permanent-magnet test point");
        const Vec3 along{B.x / bn * 1000.0, B.y / bn * 1000.0, B.z / bn * 1000.0};
        const Vec3 against{-along.x, -along.y, -along.z};

        const Vec3 Fa = run(along);
        const Vec3 Fr = run(against);
        // Along the gradient of (m . B): aligned climbs it (toward the core),
        // anti-aligned is pushed down it.
        CHECK(Fa.x < 0.0, "aligned permanent magnet not attracted: Fx=%g", Fa.x);
        CHECK(Fr.x > 0.0, "anti-aligned permanent magnet not repelled: Fx=%g", Fr.x);
        CHECK(std::fabs(mag(Fa) - mag(Fr)) < 1e-6 * std::fmax(1.0, mag(Fa)),
              "attract/repel magnitudes differ: %g vs %g", mag(Fa), mag(Fr));
    }

    // 10. Alignment torque is NON-ZERO for a permanent magnet, and zero when the
    //     moment is parallel to B. This is what finally exercises tau_max (PARAM-Q4).
    {
        Vec3 x{1.6, 0.4, 0};
        Material m = Material::PermanentMagnet;
        Vec3 vel{}; double vol = 0.027, rad = 0.15;
        const Vec3 B = FieldAt(c, p, x);
        const double bn = mag(B);
        // Perpendicular moment -> maximum torque.
        Vec3 perp{-B.y / bn * 1000.0, B.x / bn * 1000.0, 0.0};
        Vec3 para{B.x / bn * 1000.0, B.y / bn * 1000.0, B.z / bn * 1000.0};

        auto torque_of = [&](Vec3 moment) {
            Vec3 mm = moment;
            Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
            b.volume = &vol; b.radius = &rad; b.moment = &mm; b.count = 1;
            Vec3 F{}, T{}; bool s2 = false, cl = false;
            Out o; o.force = &F; o.torque = &T; o.suppressed = &s2; o.clamped = &cl;
            MagnetoStep(1.0 / 60.0, c, p, b, o);
            return mag(T);
        };
        CHECK(torque_of(perp) > 0.0, "perpendicular permanent magnet produced no torque");
        CHECK(torque_of(para) < 1e-9, "parallel moment produced torque %g",
              torque_of(para));
        CHECK(torque_of(perp) <= p.tau_max * (1.0 + 1e-9),
              "torque above clamp: %g > %g", torque_of(perp), p.tau_max);
    }

    // 11. Ferro still produces zero torque (MAT-4c) — the classes must stay distinct.
    {
        Vec3 x{1.6, 0.4, 0}; Material m = Material::Ferro; Vec3 vel{};
        double vol = 0.027, rad = 0.15;
        Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.count = 1;
        Vec3 F{}, T{}; bool s2 = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &s2; o.clamped = &cl;
        MagnetoStep(1.0 / 60.0, c, p, b, o);
        CHECK(mag(T) < 1e-12, "ferro produced alignment torque %g (MAT-4c)", mag(T));
    }

    // ---- Phase 2: conductive (MAT-5) and diamagnetic (MAT-7) ----

    // 12. Conductive: drag opposes motion ACROSS field lines, and there is no
    //     attraction at all. A copper ring is never pulled in.
    {
        Vec3 x{1.6, 0.4, 0};
        Material m = Material::Conductive;
        double vol = 0.027, rad = 0.15;
        auto force_with = [&](Vec3 v) {
            Vec3 vv = v;
            Bodies b; b.position = &x; b.velocity = &vv; b.material = &m;
            b.volume = &vol; b.radius = &rad; b.count = 1;
            Vec3 F{}, T{}; bool s2 = false, cl = false;
            Out o; o.force = &F; o.torque = &T; o.suppressed = &s2; o.clamped = &cl;
            MagnetoStep(1.0 / 60.0, c, p, b, o);
            return F;
        };
        // At rest: zero force. This is the sharpest test that there is no attraction.
        CHECK(mag(force_with(Vec3{0, 0, 0})) == 0.0,
              "conductive body at rest felt a force — it must not be attracted");

        // Moving across B: force opposes the motion.
        const Vec3 B = FieldAt(c, p, x);
        const double bn = mag(B);
        const Vec3 across{-B.y / bn, B.x / bn, 0.0};
        const Vec3 Fd = force_with(across);
        CHECK(dot3(Fd, across) < 0.0, "conductive drag did not oppose motion: %g",
              dot3(Fd, across));

        // Moving ALONG B: no drag, because v_perp is zero.
        const Vec3 along{B.x / bn, B.y / bn, B.z / bn};
        CHECK(mag(force_with(along)) < 1e-9,
              "conductive body dragged while moving along B: %g",
              mag(force_with(along)));

        // Faster motion, more drag.
        const Vec3 fast{across.x * 4.0, across.y * 4.0, across.z * 4.0};
        CHECK(mag(force_with(fast)) > mag(Fd) * 3.0,
              "conductive drag is not velocity-dependent");
    }

    // 13. Diamagnetic: pushed DOWN the gradient, i.e. away from the core — the mirror
    //     of ferro. And it must stay weak (MAT-7).
    {
        Vec3 x{1.6, 0, 0};
        Vec3 vel{}; double vol = 0.027, rad = 0.15;
        Material dm = Material::Diamagnetic;
        Bodies b; b.position = &x; b.velocity = &vel; b.material = &dm;
        b.volume = &vol; b.radius = &rad; b.count = 1;
        Vec3 F{}, T{}; bool s2 = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &s2; o.clamped = &cl;
        MagnetoStep(1.0 / 60.0, c, p, b, o);
        CHECK(F.x > 0.0, "diamagnetic body not pushed away from the core: Fx=%g", F.x);

        const double dia = mag(F);
        const double ferro = mag(forceOn(c, p, x));
        CHECK(dia < ferro, "diamagnetic force %g is not weaker than ferro %g",
              dia, ferro);
    }

    // ---- Phase 2: emitter budget (PR-9, FS-13/14/15, R-3) ----

    // 14. An emitter genuinely adds field, and the budget is a HARD cap: supplying
    //     more than emitter_max changes nothing about the field.
    {
        Vec3 probe{2.0, 0, 0};
        Emitter em[12];
        for (int k = 0; k < 12; ++k) {
            em[k].position = Vec3{0.0, 0.0, 0.6 + 0.05 * k};
            em[k].axis = Vec3{0, 1, 0};
            em[k].moment = 20.0;
        }
        Emitters none; none.items = em; none.count = 0;
        Emitters one;  one.items = em;  one.count = 1;
        Emitters cap;  cap.items = em;  cap.count = (std::size_t)p.emitter_max;
        Emitters over; over.items = em; over.count = 12;

        const double b0 = mag(FieldAt(c, &none, p, probe));
        const double b1 = mag(FieldAt(c, &one,  p, probe));
        const double bc = mag(FieldAt(c, &cap,  p, probe));
        const double bo = mag(FieldAt(c, &over, p, probe));

        CHECK(b1 != b0, "an emitter contributed nothing to the field");
        CHECK(bc != b1, "emitters beyond the first contributed nothing");
        CHECK(std::fabs(bo - bc) < 1e-12 * std::fmax(1.0, bc),
              "supplying %d emitters changed the field vs the cap of %d: %g vs %g "
              "- the budget is not a hard cap (FS-13)", 12, p.emitter_max, bo, bc);
    }

    // 15. Overflow is REPORTED, not silently dropped (FS-14). The debug overlay and
    //     the host both depend on this being visible.
    {
        Vec3 x{2.0, 0, 0}; Material m = Material::Ferro; Vec3 vel{};
        double vol = 0.027, rad = 0.15;
        Emitter em[12];
        for (int k = 0; k < 12; ++k) {
            em[k].position = Vec3{0.0, 0.0, 0.6 + 0.05 * k};
            em[k].moment = 20.0;
        }
        Bodies b; b.position = &x; b.velocity = &vel; b.material = &m;
        b.volume = &vol; b.radius = &rad; b.count = 1;
        Vec3 F{}, T{}; bool s2 = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &s2; o.clamped = &cl;

        Emitters over; over.items = em; over.count = 12;
        MagnetoStep(1.0 / 60.0, c, p, b, o, nullptr, &over);
        CHECK(o.emitters_active == p.emitter_max,
              "active emitters %d != cap %d", o.emitters_active, p.emitter_max);
        CHECK(o.emitters_culled == 12 - p.emitter_max,
              "culled %d, expected %d", o.emitters_culled, 12 - p.emitter_max);

        Emitters few; few.items = em; few.count = 3;
        MagnetoStep(1.0 / 60.0, c, p, b, o, nullptr, &few);
        CHECK(o.emitters_active == 3 && o.emitters_culled == 0,
              "under the cap: active %d culled %d", o.emitters_active,
              o.emitters_culled);
    }

    // 16. FS-15: admission order is stable — the same list always yields the same
    //     active set, so a clump does not flicker between emitter configurations.
    {
        Vec3 probe{1.8, 0.3, 0};
        Emitter em[10];
        for (int k = 0; k < 10; ++k) {
            em[k].position = Vec3{0.1 * k, 0.0, 0.6};
            em[k].moment = 15.0 + k;
        }
        Emitters e10; e10.items = em; e10.count = 10;
        const double a = mag(FieldAt(c, &e10, p, probe));
        const double b = mag(FieldAt(c, &e10, p, probe));
        CHECK(a == b, "emitter admission is not deterministic: %g vs %g", a, b);
    }

    // ---- Phase 3: pulse and AC modulation (PR-13, FS-16/17) ----

    // 17. Pulse is a one-shot envelope: it rises to a known peak and decays back.
    //     pulse_gain is the honest peak multiplier, not an approximation.
    {
        Core pc = c;
        pc.mode = Mode::Pulse;
        pc.pulse_tau_s = 0.15;
        const double base = std::fabs(ModulatedMoment(c, p));

        pc.time_s = 0.0;
        CHECK(std::fabs(std::fabs(ModulatedMoment(pc, p)) - base) < 1e-9,
              "pulse does not start at the base moment");

        pc.time_s = pc.pulse_tau_s;               // peak is exactly at t == tau
        const double peak = std::fabs(ModulatedMoment(pc, p));
        CHECK(std::fabs(peak - base * p.pulse_gain) < 1e-6 * base,
              "pulse peak %g != base * gain %g", peak, base * p.pulse_gain);

        pc.time_s = pc.pulse_tau_s * 12.0;        // long after, decayed back
        const double late = std::fabs(ModulatedMoment(pc, p));
        CHECK(late < base * 1.01, "pulse did not decay: %g vs base %g", late, base);
        CHECK(late >= base * 0.99, "pulse decayed below the base moment: %g", late);
    }

    // 18. FS-17: AC frequency is CLAMPED, so an out-of-range authored value cannot
    //     alias against the fixed 60 Hz step. Sample a full second at the tick rate
    //     and count zero crossings — an aliased signal would show the wrong count.
    {
        Core ac = c;
        ac.mode = Mode::AC;
        auto crossings = [&](double req_hz) {
            ac.ac_freq_hz = req_hz;
            int n = 0;
            double prev = 0.0;
            for (int k = 0; k <= 60; ++k) {
                ac.time_s = k / 60.0;
                const double v = ModulatedMoment(ac, p);
                if (k > 0 && ((prev < 0.0) != (v < 0.0))) ++n;
                prev = v;
            }
            return n;
        };
        // In-range: at f Hz over exactly one second the zeros fall at t = n/(2f) for
        // n = 0..2f, so there are 2f-1 INTERIOR crossings — the endpoints at t=0 and
        // t=1 are zeros but not crossings. 4 Hz -> 7. (Getting this wrong first time
        // looked like an aliasing bug; the engine was right.)
        CHECK(crossings(4.0) == 7, "4 Hz gave %d crossings, expected 7",
              crossings(4.0));
        // Out-of-range: 400 Hz is clamped to ac_freq_max (8 Hz -> 16 crossings), NOT
        // aliased down to something arbitrary.
        CHECK(crossings(400.0) == crossings(p.ac_freq_max),
              "an out-of-range AC frequency was not clamped: %d vs %d",
              crossings(400.0), crossings(p.ac_freq_max));
        CHECK(crossings(p.ac_freq_max) == 15,
              "clamped AC gave %d crossings, expected 15 at %.1f Hz",
              crossings(p.ac_freq_max), p.ac_freq_max);
    }

    // 19. Modulation reaches the field: AC actually reverses the field direction, and
    //     it does so without any special handling in the solver.
    {
        Core ac = c;
        ac.mode = Mode::AC;
        ac.ac_freq_hz = 4.0;
        Vec3 probe{2.0, 0, 0};
        ac.time_s = 1.0 / 16.0;                    // quarter cycle: near peak
        const Vec3 b_pos = FieldAt(ac, p, probe);
        ac.time_s = 3.0 / 16.0;                    // three-quarter: reversed
        const Vec3 b_neg = FieldAt(ac, p, probe);
        CHECK(mag(b_pos) > 0.0, "AC produced no field at peak");
        CHECK(dot3(b_pos, b_neg) < 0.0,
              "AC did not reverse the field across half a cycle");
    }

    // 20. DC is untouched by the modulation path — Phase 0-2 behaviour is unchanged.
    {
        Core dc = c;
        dc.mode = Mode::DC;
        dc.time_s = 12.345;
        CHECK(ModulatedMoment(dc, p) == c.moment,
              "DC moment changed with time: %g", ModulatedMoment(dc, p));
    }

    // 21. PR-7 / ATT-7: reversing core polarity breaks a latched PermanentMagnet
    //     whose moment now opposes B, while a latched Ferro body stays latched (MAT-4).
    {
        Vec3 x{0.0, p.R_latch, 0.0};
        Vec3 vel{};
        double vol = 0.027, rad = 0.15;
        unsigned char touching = 1;
        Vec3 m_pos{0.0, 1.2e6, 0.0};

        Core rev = c;
        rev.moment = -c.moment;  // reverse polarity along -y

        // (a) PermanentMagnet aligned with +y breaks when core flips to -y.
        Material mat_pm = Material::PermanentMagnet;
        Bodies bpm;
        bpm.position = &x; bpm.velocity = &vel; bpm.material = &mat_pm;
        bpm.volume = &vol; bpm.radius = &rad; bpm.moment = &m_pos;
        bpm.contacting = &touching; bpm.count = 1;
        Vec3 F{}, T{}; bool sup = false, cl = false;
        Out o; o.force = &F; o.torque = &T; o.suppressed = &sup; o.clamped = &cl;
        Latch st = Latch::Latched; int dwell = 10;
        unsigned char le = 0, be = 0;
        LatchIO L; L.state = &st; L.dwell = &dwell;
        L.latch_event = &le; L.break_event = &be;
        MagnetoStep(1.0 / 60.0, rev, p, bpm, o, &L);
        CHECK(st == Latch::Released && be == 1,
              "latched PermanentMagnet did not break on polarity reversal");

        // (b) Ferro body does NOT break on polarity reversal (MAT-4).
        Material mat_fe = Material::Ferro;
        Bodies bfe = bpm;
        bfe.material = &mat_fe;
        st = Latch::Latched; dwell = 10; le = 0; be = 0;
        MagnetoStep(1.0 / 60.0, rev, p, bfe, o, &L);
        CHECK(st == Latch::Latched && be == 0,
              "latched Ferro body broke on polarity reversal (violates MAT-4)");
    }

    // 22. PR-14 / TWIN-3: when Core::lut is attached, FieldAt samples the baked
    //     near-field inside the LUT domain and falls back to the analytic model outside.
    {
        Lut lut;
        char err[256] = {0};
        const bool ok = LoadLut("params/hero_cylinder.lut", lut, err, sizeof(err));
        CHECK(ok, "failed to load hero_cylinder.lut in test_analytic: %s", err);
        if (ok) {
            Core cl = c;
            cl.lut = &lut;
            // Inside LUT domain (r = 0.8, y = 0.2): differs from pure spherical two-pole
            // because the baked source is a 0.4x0.6m cylinder.
            const Vec3 inside{0.8, 0.2, 0.0};
            const Vec3 b_lut = FieldAt(cl, p, inside);
            const Vec3 b_ana = FieldAt(c, p, inside);
            CHECK(mag(b_lut) > 0.0, "LUT FieldAt returned zero inside domain");
            CHECK(std::fabs(mag(b_lut) - mag(b_ana)) > 1e-9,
                  "LUT FieldAt did not differ from analytic inside cylinder near-field");

            // At the axial reference boundary (0, z_max, 0): matches analytic smoothly.
            const Vec3 edge{0.0, lut.z_max, 0.0};
            const Vec3 b_edge_lut = FieldAt(cl, p, edge);
            const Vec3 b_edge_ana = FieldAt(c, p, edge);
            CHECK(std::fabs(b_edge_lut.y - b_edge_ana.y) <= 1e-6 * std::fabs(b_edge_ana.y),
                  "LUT axial boundary mismatch: %g vs %g", b_edge_lut.y, b_edge_ana.y);

            // Outside LUT domain: exact analytic fallback.
            const Vec3 outside{lut.r_max * 1.5, 0.0, 0.0};
            const Vec3 b_out_lut = FieldAt(cl, p, outside);
            const Vec3 b_out_ana = FieldAt(c, p, outside);
            CHECK(b_out_lut.x == b_out_ana.x && b_out_lut.y == b_out_ana.y &&
                  b_out_lut.z == b_out_ana.z,
                  "LUT FieldAt did not fall back to analytic outside LUT domain");
        }
    }

    // 23. v0.2 Pairwise body-to-body magnetism: with the player Core OFF (moment = 0),
    //     two free PermanentMagnets attract head-to-tail (N-S), repel head-to-head (N-N)
    //     with Newton-3rd-law symmetry, and a free PermanentMagnet attracts nearby Ferro.
    {
        Core off_core = c;
        off_core.moment = 0.0;

        Vec3 pos[2] = {{-0.3, 0.0, 0.0}, {0.3, 0.0, 0.0}};
        Vec3 vel[2] = {{}, {}};
        Material mat[2] = {Material::PermanentMagnet, Material::PermanentMagnet};
        double vol[2] = {0.027, 0.027};
        double rad[2] = {0.15, 0.15};
        Vec3 mom[2] = {{1.2e6, 0.0, 0.0}, {1.2e6, 0.0, 0.0}};  // head-to-tail along +x
        Vec3 F[2] = {{}, {}};
        Vec3 T[2] = {{}, {}};
        bool sup[2] = {false, false};
        bool cl[2] = {false, false};

        Bodies b;
        b.position = pos; b.velocity = vel; b.material = mat;
        b.volume = vol; b.radius = rad; b.moment = mom; b.count = 2;
        Out o;
        o.force = F; o.torque = T; o.suppressed = sup; o.clamped = cl;

        MagnetoStep(1.0 / 60.0, off_core, p, b, o);
        CHECK(o.pairwise_active == 2 && o.pairwise_culled == 0,
              "expected 2 active pairwise magnets, got %d/%d",
              o.pairwise_active, o.pairwise_culled);
        CHECK(F[0].x > 0.0 && F[1].x < 0.0,
              "head-to-tail free magnets did not attract: F0.x=%g F1.x=%g", F[0].x, F[1].x);
        CHECK(std::fabs(F[0].x + F[1].x) < 1e-6 * std::fmax(1.0, std::fabs(F[0].x)),
              "pairwise magnet forces violate Newton 3rd law: %g vs %g", F[0].x, F[1].x);

        // Flip second magnet to oppose (-x): North-to-North -> mutual repulsion.
        mom[1] = {-1.2e6, 0.0, 0.0};
        MagnetoStep(1.0 / 60.0, off_core, p, b, o);
        CHECK(F[0].x < 0.0 && F[1].x > 0.0,
              "head-to-head free magnets did not repel: F0.x=%g F1.x=%g", F[0].x, F[1].x);

        // Second body is Ferro: attracted toward the free PermanentMagnet at (-0.3, 0, 0).
        mat[1] = Material::Ferro;
        MagnetoStep(1.0 / 60.0, off_core, p, b, o);
        CHECK(F[1].x < 0.0,
              "free Ferro body was not attracted toward free PermanentMagnet: F1.x=%g",
              F[1].x);
    }

    // 24. v0.2 Pairwise budget cap (pairwise_max): overflow is counted, not silent.
    {
        Core off_core = c;
        off_core.moment = 0.0;
        constexpr int N = 20;
        Vec3 pos[N], vel[N], mom[N], F[N], T[N];
        Material mat[N];
        double vol[N], rad[N];
        bool sup[N], cl[N];
        for (int k = 0; k < N; ++k) {
            pos[k] = {0.5 * k, 0.0, 0.0};
            vel[k] = {};
            mat[k] = Material::PermanentMagnet;
            vol[k] = 0.027;
            rad[k] = 0.15;
            mom[k] = {0.0, 1.0e6, 0.0};
        }
        Bodies b;
        b.position = pos; b.velocity = vel; b.material = mat;
        b.volume = vol; b.radius = rad; b.moment = mom; b.count = N;
        Out o;
        o.force = F; o.torque = T; o.suppressed = sup; o.clamped = cl;
        MagnetoStep(1.0 / 60.0, off_core, p, b, o);
        CHECK(o.pairwise_active == p.pairwise_max &&
              o.pairwise_culled == N - p.pairwise_max,
              "pairwise budget cap failed: active=%d culled=%d (cap=%d)",
              o.pairwise_active, o.pairwise_culled, p.pairwise_max);
    }

    // 25. v0.3 (E-2) Per-body can_latch and break_scale.
    {
        Vec3 pos[2] = {{0.62, 0.0, 0.0}, {-0.62, 0.0, 0.0}};
        Vec3 vel[2] = {{}, {}};
        Material mat[2] = {Material::Ferro, Material::Ferro};
        double vol[2] = {0.027, 0.027};
        double rad[2] = {0.15, 0.15};
        unsigned char cont[2] = {1, 1};
        unsigned char can_l[2] = {0, 1};
        double bscale[2] = {1.0, 2.5};
        Latch st[2] = {Latch::Contacting, Latch::Contacting};
        int dwell[2] = {p.latch_dwell_ticks, p.latch_dwell_ticks};
        unsigned char lev[2] = {0, 0};
        unsigned char bev[2] = {0, 0};
        double imp[2] = {0.0, 0.0};
        Vec3 F[2], T[2];
        bool sup[2], cl[2];

        Bodies b;
        b.position = pos; b.velocity = vel; b.material = mat;
        b.volume = vol; b.radius = rad; b.contacting = cont;
        b.can_latch = can_l; b.break_scale = bscale; b.count = 2;
        Out o;
        o.force = F; o.torque = T; o.suppressed = sup; o.clamped = cl;
        LatchIO L{st, dwell, lev, bev, imp};

        MagnetoStep(1.0 / 60.0, c, p, b, o, &L);
        CHECK(st[0] == Latch::Contacting && lev[0] == 0,
              "can_latch=0 body should not latch, got state=%d", (int)st[0]);
        CHECK(st[1] == Latch::Latched && lev[1] == 1,
              "can_latch=1 body should latch, got state=%d", (int)st[1]);

        // Now test break_scale = 2.5 on body 1: an impulse of 1.5 * break_impulse
        // should NOT break it, while 2.6 * break_impulse MUST break it.
        imp[1] = 1.5 * p.break_impulse;
        MagnetoStep(1.0 / 60.0, c, p, b, o, &L);
        CHECK(st[1] == Latch::Latched && bev[1] == 0,
              "break_scale=2.5 body broke prematurely at 1.5x break_impulse");

        imp[1] = 2.6 * p.break_impulse;
        MagnetoStep(1.0 / 60.0, c, p, b, o, &L);
        CHECK(st[1] == Latch::Released && bev[1] == 1,
              "break_scale=2.5 body failed to break at 2.6x break_impulse");
    }

    // 26. v0.3 (E-3) FieldAt overload includes pairwise free PermanentMagnet bodies.
    {
        Core off_core = c;
        off_core.moment = 0.0;
        Vec3 pos[1] = {{1.0, 0.0, 0.0}};
        Vec3 vel[1] = {{}};
        Material mat[1] = {Material::PermanentMagnet};
        double vol[1] = {0.027};
        double rad[1] = {0.15};
        Vec3 mom[1] = {{0.0, 1.5e6, 0.0}};
        Latch st[1] = {Latch::Free};

        Bodies b;
        b.position = pos; b.velocity = vel; b.material = mat;
        b.volume = vol; b.radius = rad; b.moment = mom; b.count = 1;

        const Vec3 B_sample = FieldAt(off_core, nullptr, &b, st, p, {1.0, 0.5, 0.0});
        CHECK(B_sample.y > 0.0,
              "FieldAt with pairwise body did not report field when core was off: By=%g",
              B_sample.y);
    }

    // 27. v0.3 (E-5) Shape anisotropy on elongated Ferro bodies: bi-directional
    // alignment torque invariant under both polarity flip and easy-axis inversion.
    {
        Vec3 pos[1] = {{0.0, 1.4, 0.0}};  // on +y axis, B points along +y
        Vec3 vel[1] = {{}};
        Material mat[1] = {Material::Ferro};
        double vol[1] = {0.027};
        double rad[1] = {0.15};
        // 45-degree easy axis in xy plane: should torque about +z to align with +y.
        Vec3 mom[1] = {{0.70710678, 0.70710678, 0.0}};
        double aniso[1] = {0.8};
        Vec3 F_plus[1], T_plus[1], F_minus[1], T_minus[1], F_inv[1], T_inv[1];
        bool sup[1], cl[1];

        Bodies b;
        b.position = pos; b.velocity = vel; b.material = mat;
        b.volume = vol; b.radius = rad; b.moment = mom; b.anisotropy = aniso; b.count = 1;
        Out o_plus;
        o_plus.force = F_plus; o_plus.torque = T_plus; o_plus.suppressed = sup; o_plus.clamped = cl;
        MagnetoStep(1.0 / 60.0, c, p, b, o_plus);
        CHECK(T_plus[0].z > 0.0,
              "anisotropic Ferro beam at 45 deg did not torque toward +y axis: Tz=%g",
              T_plus[0].z);

        // Flip core polarity: torque must remain identical (MAT-4 + bi-directional symmetry).
        Core c_neg = c;
        c_neg.moment = -c.moment;
        Out o_minus;
        o_minus.force = F_minus; o_minus.torque = T_minus; o_minus.suppressed = sup; o_minus.clamped = cl;
        MagnetoStep(1.0 / 60.0, c_neg, p, b, o_minus);
        CHECK(std::fabs(T_plus[0].z - T_minus[0].z) < 1e-9,
              "anisotropic Ferro torque changed under core polarity reversal: %g vs %g",
              T_plus[0].z, T_minus[0].z);

        // Invert beam easy axis (u -> -u): torque must also remain identical.
        mom[0] = {-0.70710678, -0.70710678, 0.0};
        Out o_inv;
        o_inv.force = F_inv; o_inv.torque = T_inv; o_inv.suppressed = sup; o_inv.clamped = cl;
        MagnetoStep(1.0 / 60.0, c, p, b, o_inv);
        CHECK(std::fabs(T_plus[0].z - T_inv[0].z) < 1e-9,
              "anisotropic Ferro torque changed under easy-axis inversion: %g vs %g",
              T_plus[0].z, T_inv[0].z);
    }

    return report("0b.1 analytic");
}
