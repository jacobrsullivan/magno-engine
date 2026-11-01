// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// PR-14 / TWIN-5/6/7 — the baked hero-magnet LUT.
//
// The important test here is the REFUSAL path, not the happy one. A silently stale or
// corrupted LUT would look like a tuning problem forever, which is exactly why TWIN-6
// requires the runtime to fail loudly instead.
#include "magnetoforce/magnetoforce.h"
#include "harness.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace mf;

static const char* kGood = "params/hero_cylinder.lut";

static std::vector<unsigned char> read_all(const char* path) {
    std::vector<unsigned char> v;
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return v;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    v.resize((size_t)n);
    if (std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    std::fclose(f);
    return v;
}

static void write_all(const char* path, const std::vector<unsigned char>& v) {
    std::FILE* f = std::fopen(path, "wb");
    std::fwrite(v.data(), 1, v.size(), f);
    std::fclose(f);
}

int main() {
    char err[512];

    // 1. The shipped bake loads, and reports a plausible grid.
    Lut lut;
    const bool ok = LoadLut(kGood, lut, err, sizeof(err));
    CHECK(ok, "shipped LUT failed to load: %s", err);
    if (!ok) return report("lut");
    CHECK(lut.valid(), "loaded LUT is not valid");
    CHECK(lut.n_r > 1 && lut.n_z > 1, "grid %dx%d", lut.n_r, lut.n_z);
    CHECK(err[0] == '\0', "loader set an error on success: %s", err);

    // 2. TWIN-7: small enough to ship. A LUT that is not shippable is not a LUT.
    const std::vector<unsigned char> raw_bytes = read_all(kGood);
    const size_t bytes = raw_bytes.size();
    CHECK(bytes < 512 * 1024, "LUT is %zu bytes — too large to ship (TWIN-7)", bytes);
    {
        Lut mem_lut;
        CHECK(LoadLutFromBytes(raw_bytes.data(), raw_bytes.size(), "<mem>", mem_lut, err,
                               sizeof(err)),
              "LoadLutFromBytes failed on valid buffer: %s", err);
        CHECK(mem_lut.valid() && mem_lut.checksum == lut.checksum,
              "LoadLutFromBytes produced mismatched LUT");
    }

    // 3. The baked field is finite everywhere in the domain, and falls off with
    //    distance along the axis, which is the minimum sanity a bake must satisfy.
    {
        Vec3 b_near{}, b_far{};
        const bool n_ok = SampleLut(lut, Vec3{0.0, 0.0, lut.z_max * 0.55}, b_near);
        const bool f_ok = SampleLut(lut, Vec3{0.0, 0.0, lut.z_max * 0.95}, b_far);
        CHECK(n_ok && f_ok, "sampling inside the domain failed");
        const double mn = std::sqrt(b_near.x * b_near.x + b_near.y * b_near.y +
                                    b_near.z * b_near.z);
        const double mf_ = std::sqrt(b_far.x * b_far.x + b_far.y * b_far.y +
                                     b_far.z * b_far.z);
        CHECK(std::isfinite(mn) && std::isfinite(mf_), "non-finite baked field");
        CHECK(mn > mf_, "baked field does not fall off: near %g, far %g", mn, mf_);
    }

    // 4. Outside the baked domain, sampling REFUSES rather than extrapolating. The
    //    caller falls back to the analytic model; silent extrapolation would be a
    //    plausible-looking lie.
    {
        Vec3 b{};
        CHECK(!SampleLut(lut, Vec3{lut.r_max * 2.0, 0.0, 0.0}, b),
              "LUT extrapolated beyond r_max instead of refusing");
        CHECK(!SampleLut(lut, Vec3{0.0, 0.0, lut.z_max * 2.0}, b),
              "LUT extrapolated beyond z_max instead of refusing");
    }

    // 5. TWIN-6, the point of the exercise: a tampered payload is REFUSED, and the
    //    error names the cause rather than failing vaguely.
    {
        std::vector<unsigned char> v = read_all(kGood);
        CHECK(!v.empty(), "could not re-read the LUT");
        v[v.size() - 8] ^= 0xFF;               // flip a byte deep in the payload
        write_all("build/tampered.lut", v);
        Lut bad;
        CHECK(!LoadLut("build/tampered.lut", bad, err, sizeof(err)),
              "loader ACCEPTED a tampered LUT — TWIN-6 is not enforced");
        CHECK(std::strstr(err, "checksum") != nullptr,
              "refusal did not mention the checksum: %s", err);
        CHECK(!bad.valid(), "a refused LUT was partially loaded");
    }

    // 6. Truncation, wrong magic and a bad version are each refused distinctly.
    {
        std::vector<unsigned char> v = read_all(kGood);
        std::vector<unsigned char> trunc(v.begin(), v.begin() + v.size() / 2);
        write_all("build/trunc.lut", trunc);
        Lut bad;
        CHECK(!LoadLut("build/trunc.lut", bad, err, sizeof(err)),
              "loader accepted a truncated LUT");
        CHECK(std::strstr(err, "truncated") != nullptr,
              "truncation not named in the error: %s", err);

        v = read_all(kGood);
        v[0] = 'X';
        write_all("build/badmagic.lut", v);
        CHECK(!LoadLut("build/badmagic.lut", bad, err, sizeof(err)),
              "loader accepted a file with the wrong magic");

        v = read_all(kGood);
        v[8] = 99;                              // version byte
        write_all("build/badver.lut", v);
        CHECK(!LoadLut("build/badver.lut", bad, err, sizeof(err)),
              "loader accepted a LUT from a future version");
        CHECK(std::strstr(err, "version") != nullptr,
              "version mismatch not named: %s", err);

        CHECK(!LoadLut("params/does-not-exist.lut", bad, err, sizeof(err)),
              "loader accepted a missing file");
    }

    std::printf("      LUT %dx%d, %.1f KB, checksum 0x%08x — refusal path verified\n",
                lut.n_r, lut.n_z, bytes / 1024.0, lut.checksum);
    return report("phase3 LUT");
}
