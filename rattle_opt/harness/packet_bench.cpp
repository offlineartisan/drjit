// SPDX-License-Identifier: BSD-3-Clause
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

extern "C" void upstream(const TYPE *, TYPE *, size_t);
extern "C" void candidate(const TYPE *, TYPE *, size_t);

static bool measure(size_t n) {
    std::vector<TYPE> input(3 * n), a(3 * n), b(3 * n);
    std::mt19937 gen(42);
    for (auto &value : input)
        value = std::generate_canonical<TYPE, 53>(gen);

    using Clock = std::chrono::steady_clock;
    double times[2][21];
    size_t reps = 1048576 / n;
    for (int round = 0; round < 26; ++round) {
        for (int j = 0; j < 2; ++j) {
            int arm = (round + j) % 2;
            auto convert = arm ? candidate : upstream;
            TYPE *out = (arm ? b : a).data();
            auto start = Clock::now();
            for (size_t rep = 0; rep < reps; ++rep)
                convert(input.data(), out, n);
            std::chrono::duration<double, std::micro> elapsed = Clock::now() - start;
            if (round >= 5)
                times[arm][round - 5] = elapsed.count() / reps;
        }
    }
    for (auto &samples : times)
        std::sort(samples, samples + 21);
    bool same = std::memcmp(a.data(), b.data(), a.size() * sizeof(TYPE)) == 0;
    std::printf("%zu %.3f %.3f %.3fx %s\n", n, times[0][10], times[1][10],
                times[0][10] / times[1][10], same ? "equal" : "different");
    return same;
}

int main() { return measure(262144) && measure(1024) ? 0 : 1; }
