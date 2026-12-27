// SPDX-License-Identifier: BSD-3-Clause
#include <drjit/color.h>
#include <drjit/packet.h>
extern "C" void NAME(const TYPE *in, TYPE *out, size_t n) {
    using P = drjit::Packet<TYPE, WIDTH>;
    for (size_t i = 0; i < n; i += WIDTH) {
        drjit::Array<P, 3> c(drjit::load<P>(in + i), drjit::load<P>(in + n + i),
                             drjit::load<P>(in + 2 * n + i));
        auto v = drjit::CONVERT(c);
        for (int j = 0; j < 3; j++)
            drjit::store(out + j * n + i, v[j]);
    }
}
