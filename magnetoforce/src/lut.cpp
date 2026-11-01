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

bool LoadLutFromBytes(const unsigned char* raw, std::size_t len, const char* source,
                      Lut& lut, char* err, std::size_t err_len) {
    err[0] = '\0';
    if (source == nullptr) source = "<memory>";
    if (raw == nullptr || len < 32u) {
        std::snprintf(err, err_len, "%s: header truncated", source);
        return false;
    }

    char magic[8];
    unsigned int version = 0, n_r = 0, n_z = 0, checksum = 0;
    float r_max = 0.0f, z_max = 0.0f;
    std::memcpy(magic, raw, 8);
    std::memcpy(&version, raw + 8, 4);
    std::memcpy(&n_r, raw + 12, 4);
    std::memcpy(&n_z, raw + 16, 4);
    std::memcpy(&r_max, raw + 20, 4);
    std::memcpy(&z_max, raw + 24, 4);
    std::memcpy(&checksum, raw + 28, 4);

    if (std::memcmp(magic, kMagic, 8) != 0) {
        std::snprintf(err, err_len, "%s: not a MagnetoForce LUT", source);
        return false;
    }
    if (version != kVersion) {
        std::snprintf(err, err_len, "%s: LUT version %u, runtime expects %u",
                      source, version, kVersion);
        return false;
    }
    if (n_r < 2 || n_z < 2 || n_r > 4096 || n_z > 4096) {
        std::snprintf(err, err_len, "%s: implausible grid %ux%u", source, n_r, n_z);
        return false;
    }

    const std::size_t count = (std::size_t)n_r * (std::size_t)n_z * 2u;
    const std::size_t payload_bytes = count * sizeof(float);
    if (len < 32u + payload_bytes) {
        std::snprintf(err, err_len, "%s: payload truncated (wanted %zu floats)",
                      source, count);
        return false;
    }

    std::vector<float> data(count);
    std::memcpy(data.data(), raw + 32u, payload_bytes);

    // TWIN-5/TWIN-6: verify before committing anything. Refuse loudly.
    const unsigned int actual =
        fnv1a(reinterpret_cast<const unsigned char*>(data.data()), payload_bytes);
    if (actual != checksum) {
        std::snprintf(err, err_len,
                      "%s: checksum mismatch (file 0x%08x, computed 0x%08x) - the bake "
                      "and the runtime are out of sync; re-run tools/bake_lut.py",
                      source, checksum, actual);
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

bool LoadLut(const char* path, Lut& lut, char* err, std::size_t err_len) {
    err[0] = '\0';
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        std::snprintf(err, err_len, "cannot open '%s'", path);
        return false;
    }
    std::vector<unsigned char> bytes;
    unsigned char buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        bytes.insert(bytes.end(), buf, buf + n);
    }
    const bool read_failed = (std::ferror(f) != 0);
    std::fclose(f);
    if (read_failed) {
        std::snprintf(err, err_len, "error reading '%s'", path);
        return false;
    }
    return LoadLutFromBytes(bytes.data(), bytes.size(), path, lut, err, err_len);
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
