// SPDX-License-Identifier: BSD-3-Clause
// Direct C++ FFI parity and pinned multi-arm benchmark harness comparing:
//   - Dr.Jit C++ scalar / Packet<float,8/16> / Packet<double,4/8> (rgb_to_hsv, rgb_to_hsl)
//   - Proved Rattle scalar base (libdrjit_rattle.so: *_base)
//   - Proved Rattle AVX2 SIMD opt (libdrjit_rattle.so: *_opt)

#include <drjit/color.h>
#include <drjit/packet.h>
#include "drjit_rattle.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace dr = drjit;

static uint64_t fnv1a64(const void *data, size_t nbytes) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < nbytes; ++i) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

template <typename Scalar>
static void fill_test_vectors(std::vector<Scalar> &r, std::vector<Scalar> &g,
                              std::vector<Scalar> &b, size_t n_rand) {
    struct Tri { double r, g, b; };
    const Tri edges[] = {
        {0.0, 0.0, 0.0}, {1.0, 1.0, 1.0}, {0.5, 0.5, 0.5},
        {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0},
        {1.0, 1.0, 0.0}, {0.0, 1.0, 1.0}, {1.0, 0.0, 1.0},
        {0.2, 0.5, 0.8}, {0.9, 0.1, 0.2}, {0.1, 0.9, 0.8}, {0.2, 0.1, 0.9},
        {0.7, 0.7, 0.2}, {0.2, 0.7, 0.7}, {0.7, 0.2, 0.7},
        {0.05, 0.9, 0.05}, {0.4, 0.2, 0.2}, {0.3, 0.6, 0.1},
        {1.0, 0.0, 1e-9}, {1.0, -0.0, 0.0}, {-0.0, -0.0, -0.0},
        {1.0, 0.0, 1e-30}, {0.0, 1e-30, 5e-31},
        {10.0, 2.0, -3.0}, {-0.5, -0.2, -0.8},
    };
    r.clear(); g.clear(); b.clear();
    for (const auto &e : edges) {
        r.push_back(Scalar(e.r));
        g.push_back(Scalar(e.g));
        b.push_back(Scalar(e.b));
    }
    uint64_t rng = 0x123456789abcdef0ULL;
    auto next_u01 = [&]() -> Scalar {
        rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
        uint64_t v = rng * 2685821657736338717ULL;
        return Scalar((v >> 40) * (1.0 / 16777216.0));
    };
    for (size_t i = 0; i < n_rand; ++i) {
        r.push_back(next_u01());
        g.push_back(next_u01());
        b.push_back(next_u01());
    }
}

template <typename Scalar>
static size_t count_bit_diffs(const std::vector<Scalar> &a, const std::vector<Scalar> &b) {
    size_t diffs = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::memcmp(&a[i], &b[i], sizeof(Scalar)) != 0) {
            if (diffs < 5)
                printf("  DIFF idx=%zu: a=%.9g b=%.9g\n", i, (double) a[i], (double) b[i]);
            diffs++;
        }
    }
    return diffs;
}

static bool test_f32_parity() {
    std::vector<float> r, g, b;
    // Non-multiple-of-8 length (26 + 4093 = 4119) to exercise SIMD main + scalar tail
    fill_test_vectors(r, g, b, 4093);
    size_t n = r.size();

    std::vector<float> h_dr(n), s_dr(n), v_dr(n), lh_dr(n), ls_dr(n), ll_dr(n);
    for (size_t i = 0; i < n; ++i) {
        dr::Array<float, 3> c(r[i], g[i], b[i]);
        auto hsv = dr::rgb_to_hsv(c);
        auto hsl = dr::rgb_to_hsl(c);
        h_dr[i] = hsv.x(); s_dr[i] = hsv.y(); v_dr[i] = hsv.z();
        lh_dr[i] = hsl.x(); ls_dr[i] = hsl.y(); ll_dr[i] = hsl.z();
    }

    // Also test Packet<float, 8>
    size_t n8 = (n / 8) * 8;
    std::vector<float> h_p8(n8), s_p8(n8), v_p8(n8), lh_p8(n8), ls_p8(n8), ll_p8(n8);
    for (size_t i = 0; i < n8; i += 8) {
        using P8 = dr::Packet<float, 8>;
        P8 pr, pg, pb;
        for (size_t k = 0; k < 8; ++k) { pr[k] = r[i+k]; pg[k] = g[i+k]; pb[k] = b[i+k]; }
        dr::Array<P8, 3> cp(pr, pg, pb);
        auto hsv = dr::rgb_to_hsv(cp);
        auto hsl = dr::rgb_to_hsl(cp);
        for (size_t k = 0; k < 8; ++k) {
            h_p8[i+k] = hsv.x()[k]; s_p8[i+k] = hsv.y()[k]; v_p8[i+k] = hsv.z()[k];
            lh_p8[i+k] = hsl.x()[k]; ls_p8[i+k] = hsl.y()[k]; ll_p8[i+k] = hsl.z()[k];
        }
    }

    std::vector<float> h_rb(n), s_rb(n), v_rb(n), h_ro(n), s_ro(n), v_ro(n);
    std::vector<float> lh_rb(n), ls_rb(n), ll_rb(n), lh_ro(n), ls_ro(n), ll_ro(n);
    if (drjit_rattle_rgb_to_hsv_f32_base(r.data(), n, g.data(), n, b.data(), n, h_rb.data(), n, s_rb.data(), n, v_rb.data(), n) != 0) return false;
    if (drjit_rattle_rgb_to_hsv_f32_opt (r.data(), n, g.data(), n, b.data(), n, h_ro.data(), n, s_ro.data(), n, v_ro.data(), n) != 0) return false;
    if (drjit_rattle_rgb_to_hsl_f32_base(r.data(), n, g.data(), n, b.data(), n, lh_rb.data(), n, ls_rb.data(), n, ll_rb.data(), n) != 0) return false;
    if (drjit_rattle_rgb_to_hsl_f32_opt (r.data(), n, g.data(), n, b.data(), n, lh_ro.data(), n, ls_ro.data(), n, ll_ro.data(), n) != 0) return false;

    size_t d_hsv_b = count_bit_diffs(h_dr, h_rb) + count_bit_diffs(s_dr, s_rb) + count_bit_diffs(v_dr, v_rb);
    size_t d_hsv_o = count_bit_diffs(h_dr, h_ro) + count_bit_diffs(s_dr, s_ro) + count_bit_diffs(v_dr, v_ro);
    size_t d_hsl_b = count_bit_diffs(lh_dr, lh_rb) + count_bit_diffs(ls_dr, ls_rb) + count_bit_diffs(ll_dr, ll_rb);
    size_t d_hsl_o = count_bit_diffs(lh_dr, lh_ro) + count_bit_diffs(ls_dr, ls_ro) + count_bit_diffs(ll_dr, ll_ro);
    size_t d_p8 = 0;
    for (size_t i = 0; i < n8; ++i) {
        if (std::memcmp(&h_dr[i], &h_p8[i], 4) || std::memcmp(&s_dr[i], &s_p8[i], 4) || std::memcmp(&v_dr[i], &v_p8[i], 4) ||
            std::memcmp(&lh_dr[i], &lh_p8[i], 4) || std::memcmp(&ls_dr[i], &ls_p8[i], 4) || std::memcmp(&ll_dr[i], &ll_p8[i], 4))
            d_p8++;
    }
    printf("f32 parity (n=%zu): hsv(base=%zu,opt=%zu) hsl(base=%zu,opt=%zu) pkt8=%zu | digest hsv=%016llx hsl=%016llx\n",
           n, d_hsv_b, d_hsv_o, d_hsl_b, d_hsl_o, d_p8,
           (unsigned long long) fnv1a64(h_dr.data(), n * 4),
           (unsigned long long) fnv1a64(ls_dr.data(), n * 4));
    return (d_hsv_b + d_hsv_o + d_hsl_b + d_hsl_o + d_p8) == 0;
}

static bool test_f64_parity() {
    std::vector<double> r, g, b;
    fill_test_vectors(r, g, b, 4093);
    size_t n = r.size();

    std::vector<double> h_dr(n), s_dr(n), v_dr(n), lh_dr(n), ls_dr(n), ll_dr(n);
    for (size_t i = 0; i < n; ++i) {
        dr::Array<double, 3> c(r[i], g[i], b[i]);
        auto hsv = dr::rgb_to_hsv(c);
        auto hsl = dr::rgb_to_hsl(c);
        h_dr[i] = hsv.x(); s_dr[i] = hsv.y(); v_dr[i] = hsv.z();
        lh_dr[i] = hsl.x(); ls_dr[i] = hsl.y(); ll_dr[i] = hsl.z();
    }

    size_t n4 = (n / 4) * 4;
    size_t d_p4 = 0;
    for (size_t i = 0; i < n4; i += 4) {
        using P4 = dr::Packet<double, 4>;
        P4 pr, pg, pb;
        for (size_t k = 0; k < 4; ++k) { pr[k] = r[i+k]; pg[k] = g[i+k]; pb[k] = b[i+k]; }
        dr::Array<P4, 3> cp(pr, pg, pb);
        auto hsv = dr::rgb_to_hsv(cp);
        auto hsl = dr::rgb_to_hsl(cp);
        for (size_t k = 0; k < 4; ++k) {
            double vh = hsv.x()[k], vs = hsv.y()[k], vv = hsv.z()[k];
            double lh = hsl.x()[k], ls = hsl.y()[k], ll = hsl.z()[k];
            if (std::memcmp(&h_dr[i+k], &vh, 8) || std::memcmp(&s_dr[i+k], &vs, 8) || std::memcmp(&v_dr[i+k], &vv, 8) ||
                std::memcmp(&lh_dr[i+k], &lh, 8) || std::memcmp(&ls_dr[i+k], &ls, 8) || std::memcmp(&ll_dr[i+k], &ll, 8))
                d_p4++;
        }
    }

    std::vector<double> h_rb(n), s_rb(n), v_rb(n), h_ro(n), s_ro(n), v_ro(n);
    std::vector<double> lh_rb(n), ls_rb(n), ll_rb(n), lh_ro(n), ls_ro(n), ll_ro(n);
    if (drjit_rattle_rgb_to_hsv_f64_base(r.data(), n, g.data(), n, b.data(), n, h_rb.data(), n, s_rb.data(), n, v_rb.data(), n) != 0) return false;
    if (drjit_rattle_rgb_to_hsv_f64_opt (r.data(), n, g.data(), n, b.data(), n, h_ro.data(), n, s_ro.data(), n, v_ro.data(), n) != 0) return false;
    if (drjit_rattle_rgb_to_hsl_f64_base(r.data(), n, g.data(), n, b.data(), n, lh_rb.data(), n, ls_rb.data(), n, ll_rb.data(), n) != 0) return false;
    if (drjit_rattle_rgb_to_hsl_f64_opt (r.data(), n, g.data(), n, b.data(), n, lh_ro.data(), n, ls_ro.data(), n, ll_ro.data(), n) != 0) return false;

    size_t d_hsv_b = count_bit_diffs(h_dr, h_rb) + count_bit_diffs(s_dr, s_rb) + count_bit_diffs(v_dr, v_rb);
    size_t d_hsv_o = count_bit_diffs(h_dr, h_ro) + count_bit_diffs(s_dr, s_ro) + count_bit_diffs(v_dr, v_ro);
    size_t d_hsl_b = count_bit_diffs(lh_dr, lh_rb) + count_bit_diffs(ls_dr, ls_rb) + count_bit_diffs(ll_dr, ll_rb);
    size_t d_hsl_o = count_bit_diffs(lh_dr, lh_ro) + count_bit_diffs(ls_dr, ls_ro) + count_bit_diffs(ll_dr, ll_ro);
    printf("f64 parity (n=%zu): hsv(base=%zu,opt=%zu) hsl(base=%zu,opt=%zu) pkt4=%zu | digest hsv=%016llx hsl=%016llx\n",
           n, d_hsv_b, d_hsv_o, d_hsl_b, d_hsl_o, d_p4,
           (unsigned long long) fnv1a64(h_dr.data(), n * 8),
           (unsigned long long) fnv1a64(ls_dr.data(), n * 8));
    return (d_hsv_b + d_hsv_o + d_hsl_b + d_hsl_o + d_p4) == 0;
}

static void bench_rattle_ffi() {
    constexpr size_t N = 1024;
    constexpr int REPS = 200;
    std::vector<float> rf, gf, bf;
    fill_test_vectors(rf, gf, bf, N - 26);
    std::vector<float> hf(N), sf(N), vf(N);

    std::vector<double> rd, gd, bd;
    fill_test_vectors(rd, gd, bd, N - 26);
    std::vector<double> hd(N), sd(N), vd(N);

    auto measure = [](auto fn) {
        auto t0 = std::chrono::steady_clock::now();
        for (int r = 0; r < REPS; ++r) fn();
        auto t1 = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::micro>(t1 - t0).count();
    };

    std::vector<double> tf_b, tf_o, td_b, td_o;
    for (int round = 0; round < 25; ++round) {
        double a = measure([&]{ drjit_rattle_rgb_to_hsv_f32_base(rf.data(), N, gf.data(), N, bf.data(), N, hf.data(), N, sf.data(), N, vf.data(), N); });
        double b = measure([&]{ drjit_rattle_rgb_to_hsv_f32_opt (rf.data(), N, gf.data(), N, bf.data(), N, hf.data(), N, sf.data(), N, vf.data(), N); });
        double c = measure([&]{ drjit_rattle_rgb_to_hsv_f64_base(rd.data(), N, gd.data(), N, bd.data(), N, hd.data(), N, sd.data(), N, vd.data(), N); });
        double d = measure([&]{ drjit_rattle_rgb_to_hsv_f64_opt (rd.data(), N, gd.data(), N, bd.data(), N, hd.data(), N, sd.data(), N, vd.data(), N); });
        if (round >= 5) { tf_b.push_back(a); tf_o.push_back(b); td_b.push_back(c); td_o.push_back(d); }
    }
    auto med = [](std::vector<double> &v){ std::sort(v.begin(), v.end()); return v[v.size()/2]; };
    double mfb = med(tf_b), mfo = med(tf_o), mdb = med(td_b), mdo = med(td_o);
    printf("Rattle FFI HSV (N=%zu x %d reps):\n", N, REPS);
    printf("  f32: rattle-base=%.1f us -> rattle-opt(f32x8)=%.1f us (%.2fx)\n", mfb, mfo, mfb / mfo);
    printf("  f64: rattle-base=%.1f us -> rattle-opt(f64x4)=%.1f us (%.2fx)\n", mdb, mdo, mdb / mdo);
}

int main() {
    if (!test_f32_parity() || !test_f64_parity()) {
        fprintf(stderr, "PARITY FAILED\n");
        return 1;
    }
    bench_rattle_ffi();
    printf("ALL FFI PARITY CHECKS PASSED\n");
    return 0;
}
