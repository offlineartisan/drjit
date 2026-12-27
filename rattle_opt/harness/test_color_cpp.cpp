// SPDX-License-Identifier: BSD-3-Clause
// Comprehensive C++ unit & edge-case test for drjit::rgb_to_hsv and drjit::rgb_to_hsl
// across scalar float/double, RGBA passthrough, and SIMD Packet<float/double, N>.

#include <drjit/color.h>
#include <drjit/packet.h>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace dr = drjit;

static bool approx(double a, double b, double tol = 1e-5) {
    return std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= tol;
}

template <typename Entry>
static bool run_suite(const char *label) {
    using Color3 = dr::Array<Entry, 3>;
    using Color4 = dr::Array<Entry, 4>;
    using Scalar = dr::scalar_t<Entry>;
    constexpr size_t W = dr::size_v<Entry>;
    constexpr double tol = std::is_same_v<Scalar, float> ? 1e-5 : 1e-12;

    struct Case {
        double r, g, b;
        double h, s_hsv, v, s_hsl, l;
    };
    const Case cases[] = {
        // Achromatic (delta == 0)
        {0.0, 0.0, 0.0,   0.0,         0.0, 0.0, 0.0, 0.0},
        {1.0, 1.0, 1.0,   0.0,         0.0, 1.0, 0.0, 1.0},
        {0.5, 0.5, 0.5,   0.0,         0.0, 0.5, 0.0, 0.5},
        // Primaries (all 3 sectors: r, g, b)
        {1.0, 0.0, 0.0,   0.0,         1.0, 1.0, 1.0, 0.5},
        {0.0, 1.0, 0.0,   1.0 / 3.0,   1.0, 1.0, 1.0, 0.5},
        {0.0, 0.0, 1.0,   2.0 / 3.0,   1.0, 1.0, 1.0, 0.5},
        // Secondaries (sector boundary ties: r==g, g==b, r==b)
        {1.0, 1.0, 0.0,   1.0 / 6.0,   1.0, 1.0, 1.0, 0.5},
        {0.0, 1.0, 1.0,   0.5,         1.0, 1.0, 1.0, 0.5},
        {1.0, 0.0, 1.0,   5.0 / 6.0,   1.0, 1.0, 1.0, 0.5},
        // Negative hue wrap in r-dominant sector (g < b)
        {0.9, 0.1, 0.2,   47.0 / 48.0, 8.0 / 9.0, 0.9, 0.8, 0.5},
        // Positive hue in r-dominant sector (g > b)
        {0.9, 0.2, 0.1,   1.0 / 48.0,  8.0 / 9.0, 0.9, 0.8, 0.5},
        // g-dominant sector (both b < r and b > r)
        {0.1, 0.9, 0.8,   23.0 / 48.0, 8.0 / 9.0, 0.9, 0.8, 0.5},
        {0.3, 0.6, 0.1,   4.0 / 15.0,  5.0 / 6.0, 0.6, 5.0 / 7.0, 0.35},
        // b-dominant sector (both r < g and r > g)
        {0.2, 0.5, 0.8,   7.0 / 12.0,  0.75, 0.8, 0.6, 0.5},
        {0.2, 0.1, 0.9,   11.0 / 16.0, 8.0 / 9.0, 0.9, 0.8, 0.5},
        // Signed zero edge case
        {1.0, -0.0, 0.0,  0.0,         1.0, 1.0, 1.0, 0.5},
    };
    const size_t n_cases = sizeof(cases) / sizeof(cases[0]);

    // Pack distinct cases across lanes of Entry to test divergent SIMD lanes simultaneously!
    for (size_t base = 0; base < n_cases; ++base) {
        Color3 c3;
        Color4 c4;
        for (size_t k = 0; k < W; ++k) {
            const auto &tc = cases[(base + k) % n_cases];
            Scalar a = Scalar(0.25 + 0.03 * double(k));
            if constexpr (dr::is_array_v<Entry>) {
                c3.x()[k] = Scalar(tc.r); c3.y()[k] = Scalar(tc.g); c3.z()[k] = Scalar(tc.b);
                c4.x()[k] = Scalar(tc.r); c4.y()[k] = Scalar(tc.g); c4.z()[k] = Scalar(tc.b); c4.w()[k] = a;
            } else {
                c3.x() = Scalar(tc.r); c3.y() = Scalar(tc.g); c3.z() = Scalar(tc.b);
                c4.x() = Scalar(tc.r); c4.y() = Scalar(tc.g); c4.z() = Scalar(tc.b); c4.w() = a;
            }
        }
        Color3 hsv = dr::rgb_to_hsv(c3);
        Color3 hsl = dr::rgb_to_hsl(c3);
        Color4 hsv4 = dr::rgb_to_hsv(c4);
        Color4 hsl4 = dr::rgb_to_hsl(c4);
        Color3 rt_hsv = dr::hsv_to_rgb(hsv);
        Color3 rt_hsl = dr::hsl_to_rgb(hsl);

        for (size_t k = 0; k < W; ++k) {
            const auto &tc = cases[(base + k) % n_cases];
            auto lane = [](const Entry &e, size_t idx) -> double {
                if constexpr (dr::is_array_v<Entry>) return double(e[idx]);
                else { (void) idx; return double(e); }
            };
            double hh = lane(hsv.x(), k), ss = lane(hsv.y(), k), vv = lane(hsv.z(), k);
            double lh = lane(hsl.x(), k), ls = lane(hsl.y(), k), ll = lane(hsl.z(), k);
            if (!approx(hh, tc.h, tol) || !approx(ss, tc.s_hsv, tol) || !approx(vv, tc.v, tol)) {
                fprintf(stderr, "FAIL %s hsv case %zu: got (%.9g,%.9g,%.9g) want (%.9g,%.9g,%.9g)\n",
                        label, (base + k) % n_cases, hh, ss, vv, tc.h, tc.s_hsv, tc.v);
                return false;
            }
            if (!approx(lh, tc.h, tol) || !approx(ls, tc.s_hsl, tol) || !approx(ll, tc.l, tol)) {
                fprintf(stderr, "FAIL %s hsl case %zu: got (%.9g,%.9g,%.9g) want (%.9g,%.9g,%.9g)\n",
                        label, (base + k) % n_cases, lh, ls, ll, tc.h, tc.s_hsl, tc.l);
                return false;
            }
            if (!approx(lane(rt_hsv.x(), k), tc.r, 1e-4) || !approx(lane(rt_hsv.y(), k), tc.g, 1e-4) || !approx(lane(rt_hsv.z(), k), tc.b, 1e-4)) {
                fprintf(stderr, "FAIL %s hsv roundtrip case %zu\n", label, (base + k) % n_cases);
                return false;
            }
            if (!approx(lane(rt_hsl.x(), k), tc.r, 1e-4) || !approx(lane(rt_hsl.y(), k), tc.g, 1e-4) || !approx(lane(rt_hsl.z(), k), tc.b, 1e-4)) {
                fprintf(stderr, "FAIL %s hsl roundtrip case %zu\n", label, (base + k) % n_cases);
                return false;
            }
            // Alpha passthrough
            Scalar want_a = Scalar(0.25 + 0.03 * double(k));
            if (lane(hsv4.w(), k) != double(want_a) || lane(hsl4.w(), k) != double(want_a)) {
                fprintf(stderr, "FAIL %s alpha passthrough\n", label);
                return false;
            }
        }
    }
    printf("PASS %s (%zu divergent-lane batches)\n", label, n_cases);
    return true;
}

int main() {
    bool ok = true;
    ok &= run_suite<float>("scalar float");
    ok &= run_suite<double>("scalar double");
    ok &= run_suite<dr::Packet<float, 4>>("Packet<float,4>");
    ok &= run_suite<dr::Packet<float, 8>>("Packet<float,8>");
    ok &= run_suite<dr::Packet<float, 16>>("Packet<float,16>");
    ok &= run_suite<dr::Packet<double, 4>>("Packet<double,4>");
    ok &= run_suite<dr::Packet<double, 8>>("Packet<double,8>");
    return ok ? 0 : 1;
}
