// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magnetoforce/magnetoforce.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace mf {
namespace {

constexpr double kPi = 3.14159265358979323846;

double vecMag(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

double gradBmag(const Core& c, const Params& p, double r) {
    const double h = 1e-6 * r;
    const double a = vecMag(FieldAt(c, p, Vec3{r + h, 0, 0}));
    const double b = vecMag(FieldAt(c, p, Vec3{r - h, 0, 0}));
    return std::fabs(a - b) / (2.0 * h);
}

struct Field { const char* key; double Params::*member; };
struct IntField { const char* key; int Params::*member; };

const IntField kIntFields[] = {
    {"emitter_max",  &Params::emitter_max},
    {"pairwise_max", &Params::pairwise_max},
};

const Field kFields[] = {
    {"r_core",        &Params::r_core},
    {"R_latch",       &Params::R_latch},
    {"R_near",        &Params::R_near},
    {"R_field",       &Params::R_field},
    {"delta",         &Params::delta},
    {"R_phys",        &Params::R_phys},
    {"falloff_p",     &Params::falloff_p},
    {"falloff_comp",  &Params::falloff_comp},
    {"F_max",         &Params::F_max},
    {"tau_max",       &Params::tau_max},
    {"r_obj_ref",     &Params::r_obj_ref},
    {"chi",           &Params::chi},
    {"m_sat",         &Params::m_sat},
    {"gain_attract",  &Params::gain_attract},
    {"gain_align",    &Params::gain_align},
    {"moment_max",    &Params::moment_max},
    {"latch_force_frac", &Params::latch_force_frac},
    {"break_field_frac", &Params::break_field_frac},
    {"break_impulse",    &Params::break_impulse},
    {"field_reach",      &Params::field_reach},
    {"v_impact_max",     &Params::v_impact_max},
    {"overlap_k_max",    &Params::overlap_k_max},
    {"sigma",            &Params::sigma},
    {"dia_gain",         &Params::dia_gain},
    {"pairwise_gain",    &Params::pairwise_gain},
};

char* trim(char* s) {
    while (*s == ' ' || *s == '\t') ++s;
    char* e = s + std::strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r')) --e;
    *e = '\0';
    return s;
}

}  // namespace

// Deliberately tiny: key=value, '#' comments, blank lines. No JSON dependency for a
// file with thirteen numbers in it (KISS).
//
// Parsing is separate from file I/O so a caller that cannot use fopen can still load a
// sheet. The Godot build needs exactly that: on iOS the sheet lives inside the exported
// .pck, which only Godot's FileAccess can read, and the old fopen-only path meant the
// sheet never loaded on device at all (activity_log I-65).
bool LoadParamsFromText(const char* text, const char* source, Params& p, char* err,
                        std::size_t err_len) {
    if (text == nullptr) {
        std::snprintf(err, err_len, "%s: no text to parse", source ? source : "<text>");
        return false;
    }
    if (source == nullptr) source = "<text>";
    Params scratch = p;  // only commit on full success
    char line[512];
    int lineno = 0;
    const char* cur = text;
    while (*cur != '\0') {
        // Copy one line out, so the trim/strchr parsing below can keep writing into a
        // mutable buffer exactly as it did when fgets filled it.
        const char* nl = std::strchr(cur, '\n');
        std::size_t len = (nl != nullptr) ? (std::size_t)(nl - cur) : std::strlen(cur);
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        std::memcpy(line, cur, len);
        line[len] = '\0';
        cur = (nl != nullptr) ? nl + 1 : cur + std::strlen(cur);

        ++lineno;
        char* s = trim(line);
        if (*s == '\0' || *s == '#') continue;
        char* eq = std::strchr(s, '=');
        if (!eq) {
            std::snprintf(err, err_len, "%s:%d: expected key=value", source, lineno);
            return false;
        }
        *eq = '\0';
        char* key = trim(s);
        char* val = trim(eq + 1);
        char* endp = nullptr;
        const double v = std::strtod(val, &endp);
        if (endp == val || (endp && *trim(endp) != '\0')) {
            std::snprintf(err, err_len, "%s:%d: '%s' is not a number", source, lineno,
                          val);
            return false;
        }
        bool found = false;
        for (const IntField& fld : kIntFields) {
            if (std::strcmp(fld.key, key) == 0) {
                scratch.*(fld.member) = (int)v;
                found = true;
                break;
            }
        }
        if (found) continue;
        for (const Field& fld : kFields) {
            if (std::strcmp(fld.key, key) == 0) {
                scratch.*(fld.member) = v;
                found = true;
                break;
            }
        }
        // An unknown key is an error. A typo in a tuning file must not silently keep
        // the old value and look like the tune did nothing.
        if (!found) {
            std::snprintf(err, err_len, "%s:%d: unknown key '%s'", source, lineno, key);
            return false;
        }
    }
    p = scratch;
    err[0] = '\0';
    return true;
}

bool LoadParams(const char* path, Params& p, char* err, std::size_t err_len) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        std::snprintf(err, err_len, "cannot open '%s'", path);
        return false;
    }
    std::string text;
    char buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    const bool read_failed = (std::ferror(f) != 0);
    std::fclose(f);
    if (read_failed) {
        std::snprintf(err, err_len, "error reading '%s'", path);
        return false;
    }
    return LoadParamsFromText(text.c_str(), path, p, err, err_len);
}

void FitParams(Params& p) {
    if (p.R_latch <= p.r_core) p.R_latch = 1.5 * p.r_core;
    p.R_phys = 1.5 * p.R_latch;
    p.R_field = p.R_latch + p.field_reach;
    p.tau_max = p.F_max * p.r_obj_ref;

    Core c;
    c.moment = p.moment_max;

    const double edge = 2.0 * p.r_obj_ref;
    const double V_ref = edge * edge * edge;  // 0.3 m reference cube when r_obj_ref = 0.15
    const double kMu0 = 4.0 * kPi * 1.0e-7;

    // PARAM-4: a saturated body at R_latch feels F_max.
    const double gB = gradBmag(c, p, p.R_latch);
    if (gB > 0.0) p.m_sat = p.F_max / gB;

    // Saturation onset at R_phys = 1.5 * R_latch: chi * V * |B| / mu0 = m_sat.
    const double B_onset = vecMag(FieldAt(c, p, Vec3{p.R_phys, 0, 0}));
    if (V_ref * B_onset > 0.0) p.chi = p.m_sat * kMu0 / (V_ref * B_onset);

    // FS-7b: solve compensation exponent across [R_phys, R_field].
    p.falloff_comp = 0.0;
    auto Fmag = [&](double r) {
        Vec3 x{r, 0, 0}, vel{}, F{}, T{};
        Material m = Material::Ferro;
        double vol = V_ref, rad = p.r_obj_ref;
        bool s2 = false, cl = false;
        Bodies b;
        b.position = &x;
        b.velocity = &vel;
        b.material = &m;
        b.volume = &vol;
        b.radius = &rad;
        b.count = 1;
        Out o;
        o.force = &F;
        o.torque = &T;
        o.suppressed = &s2;
        o.clamped = &cl;
        MagnetoStep(1.0 / 60.0, c, p, b, o);
        return vecMag(F);
    };
    const double f_lo = Fmag(p.R_phys);
    const double f_hi = Fmag(p.R_field);
    if (f_lo > 0.0 && f_hi > 0.0 && p.R_field > p.R_phys) {
        const double n_meas = std::log(f_lo / f_hi) / std::log(p.R_field / p.R_phys);
        p.falloff_comp = n_meas - p.falloff_p;
    }

    // MAT-5: conductive ring entering at 3 m/s loses half its speed over 1 m.
    const double m_ring = 2.5;
    const double V_ring = 0.02;
    const double v_in = 3.0, target = 1.5, span = 1.0;
    auto speed_after = [&](double sigma) {
        double r = p.R_phys + span, v = v_in;
        const double dt2 = 1.0 / 2000.0;
        while (r > p.R_phys && v > 1e-6) {
            const Vec3 B = FieldAt(c, p, Vec3{r, 0, 0});
            const double B2 = B.x * B.x + B.y * B.y + B.z * B.z;
            const double a = sigma * V_ring * B2 * v / m_ring;
            v -= a * dt2;
            r -= v * dt2;
        }
        return v;
    };
    double lo = 1.0e6, hi = 1.0e16;
    for (int it = 0; it < 80; ++it) {
        const double mid = std::sqrt(lo * hi);
        if (speed_after(mid) > target) lo = mid;
        else hi = mid;
    }
    p.sigma = std::sqrt(lo * hi);
}

}  // namespace mf
