// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magnetoforce/magnetoforce.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace mf {
namespace {

constexpr char kMagic[8] = {'M', 'F', 'L', 'U', 'T', 0, 0, 0};
constexpr unsigned int kVersion = 1;

// FNV-1a, matching tools/bake_lut.py exactly. Any drift between the two is itself a
// checksum failure, which is the point.
unsigned int fnv1a(const unsigned char* p, std::size_t n) {
    unsigned int h = 0x811C9DC5u;
    for (std::size_t i = 0; i < n; ++i) {
        h ^= (unsigned int)p[i];
        h *= 0x01000193u;
    }
    return h;
}

}  // namespace

bool LoadLut(const char* path, Lut& lut, char* err, std::size_t err_len) {
    err[0] = '\0';
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        std::snprintf(err, err_len, "cannot open '%s'", path);
        return false;
    }
    char magic[8];
    unsigned int version = 0, n_r = 0, n_z = 0, checksum = 0;
    float r_max = 0.0f, z_max = 0.0f;
    bool ok = std::fread(magic, 1, 8, f) == 8 &&
              std::fread(&version, 4, 1, f) == 1 &&
              std::fread(&n_r, 4, 1, f) == 1 &&
              std::fread(&n_z, 4, 1, f) == 1 &&
              std::fread(&r_max, 4, 1, f) == 1 &&
              std::fread(&z_max, 4, 1, f) == 1 &&
              std::fread(&checksum, 4, 1, f) == 1;
    if (!ok) {
        std::snprintf(err, err_len, "%s: header truncated", path);
        std::fclose(f);
        return false;
    }
    if (std::memcmp(magic, kMagic, 8) != 0) {
        std::snprintf(err, err_len, "%s: not a MagnetoForce LUT", path);
        std::fclose(f);
        return false;
    }
    if (version != kVersion) {
        std::snprintf(err, err_len, "%s: LUT version %u, runtime expects %u",
                      path, version, kVersion);
        std::fclose(f);
        return false;
    }
    if (n_r < 2 || n_z < 2 || n_r > 4096 || n_z > 4096) {
        std::snprintf(err, err_len, "%s: implausible grid %ux%u", path, n_r, n_z);
        std::fclose(f);
        return false;
    }

    const std::size_t count = (std::size_t)n_r * (std::size_t)n_z * 2u;
    std::vector<float> data(count);
    if (std::fread(data.data(), sizeof(float), count, f) != count) {
        std::snprintf(err, err_len, "%s: payload truncated (wanted %zu floats)",
                      path, count);
        std::fclose(f);
        return false;
    }
    std::fclose(f);

    // TWIN-5/TWIN-6: verify before committing anything. Refuse loudly.
    const unsigned int actual =
        fnv1a(reinterpret_cast<const unsigned char*>(data.data()),
              count * sizeof(float));
    if (actual != checksum) {
        std::snprintf(err, err_len,
                      "%s: checksum mismatch (file 0x%08x, computed 0x%08x) - the bake "
                      "and the runtime are out of sync; re-run tools/bake_lut.py",
                      path, checksum, actual);
        return false;
    }

    lut.n_r = (int)n_r;
    lut.n_z = (int)n_z;
    lut.r_max = (double)r_max;
    lut.z_max = (double)z_max;
    lut.checksum = checksum;
    lut.data.swap(data);
    return true;
}

bool SampleLut(const Lut& lut, const Vec3& local, Vec3& out_B) {
    if (!lut.valid()) return false;
    const double r = std::sqrt(local.x * local.x + local.y * local.y);
    const double z = local.z;
    if (r > lut.r_max || z < -lut.z_max || z > lut.z_max) return false;

    const double fr = r / lut.r_max * (lut.n_r - 1);
    const double fz = (z + lut.z_max) / (2.0 * lut.z_max) * (lut.n_z - 1);
    int i0 = (int)fr, j0 = (int)fz;
    if (i0 >= lut.n_r - 1) i0 = lut.n_r - 2;
    if (j0 >= lut.n_z - 1) j0 = lut.n_z - 2;
    const double tr = fr - i0, tz = fz - j0;

    auto at = [&](int i, int j, int c) {
        return (double)lut.data[((std::size_t)i * lut.n_z + j) * 2 + c];
    };
    const double br =
        (1 - tr) * ((1 - tz) * at(i0, j0, 0) + tz * at(i0, j0 + 1, 0)) +
        tr       * ((1 - tz) * at(i0 + 1, j0, 0) + tz * at(i0 + 1, j0 + 1, 0));
    const double bz =
        (1 - tr) * ((1 - tz) * at(i0, j0, 1) + tz * at(i0, j0 + 1, 1)) +
        tr       * ((1 - tz) * at(i0 + 1, j0, 1) + tz * at(i0 + 1, j0 + 1, 1));

    // Rotate the radial component back out to the sample's azimuth.
    if (r > 1e-9) {
        out_B = Vec3{br * local.x / r, br * local.y / r, bz};
    } else {
        out_B = Vec3{0.0, 0.0, bz};
    }
    return true;
}

}  // namespace mf
