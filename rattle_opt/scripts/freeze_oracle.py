#!/usr/bin/env python3
"""Independent exact-rational (fractions.Fraction) accuracy reference and golden
compatibility oracle for Dr.Jit's RGB -> Hue / HSV / HSL conversions (scalar and SIMD Packet)."""
from fractions import Fraction
import hashlib
import os
import struct
import subprocess
import sys
import tempfile


def exact_rgb_to_hsv_hsl(r_f: float, g_f: float, b_f: float):
    r, g, b = Fraction(r_f), Fraction(g_f), Fraction(b_f)
    cmax = max(r, g, b)
    cmin = min(r, g, b)
    delta = cmax - cmin
    if delta <= 0:
        h = Fraction(0)
    else:
        if cmax == r:
            h_raw = (g - b) / delta
        elif cmax == g:
            h_raw = Fraction(2) + (b - r) / delta
        else:
            h_raw = Fraction(4) + (r - g) / delta
        h = (h_raw / 6) % 1
    s_hsv = delta / cmax if cmax > 0 else Fraction(0)
    l_hsl = (cmax + cmin) / 2
    denom = Fraction(1) - abs(cmax + cmin - Fraction(1))
    s_hsl = delta / denom if denom > 0 else Fraction(0)
    return (h, s_hsv, cmax), (h, s_hsl, l_hsl)


def gen_inputs(n_rand: int = 1024):
    # 24 edge cases + 1024 random = 1048 (multiple of 8 for Packet<f32,8> and Packet<f64,4>)
    edges = [
        (0.0, 0.0, 0.0), (1.0, 1.0, 1.0), (0.5, 0.5, 0.5),
        (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0),
        (1.0, 1.0, 0.0), (0.0, 1.0, 1.0), (1.0, 0.0, 1.0),
        (0.2, 0.5, 0.8), (0.9, 0.1, 0.2), (0.1, 0.9, 0.8),
        (0.2, 0.1, 0.9), (0.7, 0.7, 0.2), (0.2, 0.7, 0.7),
        (0.7, 0.2, 0.7), (0.05, 0.9, 0.05), (0.4, 0.2, 0.2),
        (0.3, 0.6, 0.1), (1.0, 0.0, 1e-9), (1.0, -0.0, 0.0),
        (-0.0, -0.0, -0.0), (1e-30, 0.0, 0.0), (0.0, 1e-30, 5e-31),
    ]
    out = list(edges)
    rng = 0x123456789ABCDEF0
    mask = (1 << 64) - 1

    def next_u01():
        nonlocal rng
        rng ^= (rng >> 12) & mask
        rng ^= (rng << 25) & mask
        rng ^= (rng >> 27) & mask
        v = (rng * 2685821657736338717) & mask
        return (v >> 40) * (1.0 / 16777216.0)

    for _ in range(n_rand):
        out.append((next_u01(), next_u01(), next_u01()))
    return out


def main():
    repo_root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
    triples = gen_inputs(1024)
    cpp_src = r"""
#include <drjit/color.h>
#include <drjit/packet.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
namespace dr = drjit;
int main() {
    uint32_t n = 0;
    if (fread(&n, 4, 1, stdin) != 1) return 1;
    std::vector<double> inp(3 * n);
    if (fread(inp.data(), sizeof(double), 3 * n, stdin) != 3 * n) return 2;
    std::vector<float> out_f32_s(6 * n), out_f32_p(6 * n);
    std::vector<double> out_f64_s(6 * n), out_f64_p(6 * n);
    for (uint32_t i = 0; i < n; ++i) {
        dr::Array<float, 3> cf((float)inp[3*i], (float)inp[3*i+1], (float)inp[3*i+2]);
        auto hf = dr::rgb_to_hsv(cf), lf = dr::rgb_to_hsl(cf);
        out_f32_s[6*i+0] = hf.x(); out_f32_s[6*i+1] = hf.y(); out_f32_s[6*i+2] = hf.z();
        out_f32_s[6*i+3] = lf.x(); out_f32_s[6*i+4] = lf.y(); out_f32_s[6*i+5] = lf.z();
        dr::Array<double, 3> cd(inp[3*i], inp[3*i+1], inp[3*i+2]);
        auto hd = dr::rgb_to_hsv(cd), ld = dr::rgb_to_hsl(cd);
        out_f64_s[6*i+0] = hd.x(); out_f64_s[6*i+1] = hd.y(); out_f64_s[6*i+2] = hd.z();
        out_f64_s[6*i+3] = ld.x(); out_f64_s[6*i+4] = ld.y(); out_f64_s[6*i+5] = ld.z();
    }
    for (uint32_t i = 0; i + 8 <= n; i += 8) {
        using P8 = dr::Packet<float, 8>;
        P8 pr, pg, pb;
        for (int k = 0; k < 8; ++k) {
            pr[k] = (float)inp[3*(i+k)]; pg[k] = (float)inp[3*(i+k)+1]; pb[k] = (float)inp[3*(i+k)+2];
        }
        dr::Array<P8, 3> cp(pr, pg, pb);
        auto hf = dr::rgb_to_hsv(cp), lf = dr::rgb_to_hsl(cp);
        for (int k = 0; k < 8; ++k) {
            out_f32_p[6*(i+k)+0] = hf.x()[k]; out_f32_p[6*(i+k)+1] = hf.y()[k]; out_f32_p[6*(i+k)+2] = hf.z()[k];
            out_f32_p[6*(i+k)+3] = lf.x()[k]; out_f32_p[6*(i+k)+4] = lf.y()[k]; out_f32_p[6*(i+k)+5] = lf.z()[k];
        }
    }
    for (uint32_t i = 0; i + 4 <= n; i += 4) {
        using P4 = dr::Packet<double, 4>;
        P4 pr, pg, pb;
        for (int k = 0; k < 4; ++k) {
            pr[k] = inp[3*(i+k)]; pg[k] = inp[3*(i+k)+1]; pb[k] = inp[3*(i+k)+2];
        }
        dr::Array<P4, 3> cp(pr, pg, pb);
        auto hd = dr::rgb_to_hsv(cp), ld = dr::rgb_to_hsl(cp);
        for (int k = 0; k < 4; ++k) {
            out_f64_p[6*(i+k)+0] = hd.x()[k]; out_f64_p[6*(i+k)+1] = hd.y()[k]; out_f64_p[6*(i+k)+2] = hd.z()[k];
            out_f64_p[6*(i+k)+3] = ld.x()[k]; out_f64_p[6*(i+k)+4] = ld.y()[k]; out_f64_p[6*(i+k)+5] = ld.z()[k];
        }
    }
    if (std::memcmp(out_f32_s.data(), out_f32_p.data(), out_f32_s.size() * 4) != 0) return 3;
    if (std::memcmp(out_f64_s.data(), out_f64_p.data(), out_f64_s.size() * 8) != 0) return 4;
    fwrite(out_f32_p.data(), sizeof(float), out_f32_p.size(), stdout);
    fwrite(out_f64_p.data(), sizeof(double), out_f64_p.size(), stdout);
    return 0;
}
"""
    with tempfile.TemporaryDirectory() as td:
        src_p = os.path.join(td, "oracle.cpp")
        bin_p = os.path.join(td, "oracle")
        with open(src_p, "w") as f:
            f.write(cpp_src)
        subprocess.run(
            ["g++", "-O3", "-std=c++17", "-mavx2", "-mfma", "-fno-fast-math", "-ffp-contract=off",
             f"-I{repo_root}/include", f"-I{repo_root}/ext/drjit-core/include",
             src_p, "-o", bin_p],
            check=True,
        )
        payload = struct.pack("<I", len(triples)) + b"".join(
            struct.pack("<ddd", r, g, b) for r, g, b in triples
        )
        raw = subprocess.run([bin_p], input=payload, stdout=subprocess.PIPE, check=True).stdout

    n = len(triples)
    f32_bytes = raw[: 6 * n * 4]
    f64_bytes = raw[6 * n * 4 :]
    assert len(f64_bytes) == 6 * n * 8
    f32_vals = struct.unpack(f"<{6*n}f", f32_bytes)
    f64_vals = struct.unpack(f"<{6*n}d", f64_bytes)

    max_hue_err_f32 = 0.0
    max_hue_err_f64 = 0.0
    max_all_err_f32 = 0.0
    max_all_err_f64 = 0.0
    for i, (r, g, b) in enumerate(triples):
        rf = struct.unpack("<f", struct.pack("<f", r))[0]
        gf = struct.unpack("<f", struct.pack("<f", g))[0]
        bf = struct.unpack("<f", struct.pack("<f", b))[0]
        (eh32, esv32, ev32), (_, esl32, el32) = exact_rgb_to_hsv_hsl(rf, gf, bf)
        (eh64, esv64, ev64), (_, esl64, el64) = exact_rgb_to_hsv_hsl(r, g, b)

        def hdist(val, ref):
            d = abs(Fraction(val) - ref)
            return float(min(d, abs(d - 1)))

        he32 = max(hdist(f32_vals[6*i+0], eh32), hdist(f32_vals[6*i+3], eh32))
        he64 = max(hdist(f64_vals[6*i+0], eh64), hdist(f64_vals[6*i+3], eh64))
        max_hue_err_f32 = max(max_hue_err_f32, he32)
        max_hue_err_f64 = max(max_hue_err_f64, he64)
        # Skip 1e-30 underflow cases for HSL saturation `1 - |cmax+cmin-1|` cancellation
        if max(r, g, b) == 0.0 or max(r, g, b) >= 1e-6:
            max_all_err_f32 = max(
                max_all_err_f32, he32,
                float(abs(Fraction(f32_vals[6*i+1]) - esv32)),
                float(abs(Fraction(f32_vals[6*i+2]) - ev32)),
                float(abs(Fraction(f32_vals[6*i+4]) - esl32)),
                float(abs(Fraction(f32_vals[6*i+5]) - el32)),
            )
            max_all_err_f64 = max(
                max_all_err_f64, he64,
                float(abs(Fraction(f64_vals[6*i+1]) - esv64)),
                float(abs(Fraction(f64_vals[6*i+2]) - ev64)),
                float(abs(Fraction(f64_vals[6*i+4]) - esl64)),
                float(abs(Fraction(f64_vals[6*i+5]) - el64)),
            )

    h32 = hashlib.sha256(f32_bytes).hexdigest()
    h64 = hashlib.sha256(f64_bytes).hexdigest()
    print(f"Oracle N={n} triples (scalar == Packet<f32,8> / Packet<f64,4> bit-exact):")
    print(f"  f32 SHA-256 = {h32}  max_hue_err={max_hue_err_f32:.3e}  max_in_gamut_err={max_all_err_f32:.3e}")
    print(f"  f64 SHA-256 = {h64}  max_hue_err={max_hue_err_f64:.3e}  max_in_gamut_err={max_all_err_f64:.3e}")

    if "--verify" in sys.argv:
        idx = sys.argv.index("--verify")
        want32, want64 = sys.argv[idx + 1], sys.argv[idx + 2]
        if h32 != want32 or h64 != want64:
            print("ORACLE MISMATCH!", file=sys.stderr)
            sys.exit(1)
        print("ORACLE VERIFIED: exact SHA-256 match (0 bit diffs)")


if __name__ == "__main__":
    main()
