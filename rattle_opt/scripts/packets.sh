#!/usr/bin/env bash
# Compare two header trees without mixing their template instantiations.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$2
mkdir -p "$out"
for compiler in g++ clang++; do
    for type in float double; do
        width=16
        if [[ $type == double ]]; then width=8; fi
        for fn in rgb_to_hsv rgb_to_hsl; do
            name="$compiler-$type-$fn"
            if [[ $1 == run ]]; then
                echo "$name"
                "$out/$name"
                continue
            fi
            flags=(-O3 -DNDEBUG -std=c++17 -march=native -fno-math-errno -ffp-contract=fast
                   -fno-trapping-math -fno-strict-aliasing -I../ext/drjit-core/include
                   -DTYPE="$type" -DWIDTH="$width" -DCONVERT="$fn")
            "$compiler" "${flags[@]}" -I../include -DNAME=upstream -c harness/packet_kernel.cpp -o "$out/base.o"
            "$compiler" "${flags[@]}" -I"$1/include" -DNAME=candidate -c harness/packet_kernel.cpp -o "$out/opt.o"
            "$compiler" "${flags[@]}" harness/packet_bench.cpp "$out/base.o" "$out/opt.o" -o "$out/$name"
        done
    done
done
