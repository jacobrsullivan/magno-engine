// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magnetoforce/magnetoforce.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace mf {
namespace {

struct Field { const char* key; double Params::*member; };
struct IntField { const char* key; int Params::*member; };

const IntField kIntFields[] = {
    {"emitter_max", &Params::emitter_max},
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

}  // namespace mf
