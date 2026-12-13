#include "centered_lkk.hpp"

#include <array>
#include <bit>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using reist::paper::centered_reducer;

void check(const centered_reducer &reducer, std::int64_t t, std::int64_t b) {
    if (t < INT32_MIN || t > INT32_MAX) {
        return;
    }
    const auto x = static_cast<std::int32_t>(t);
    const auto h = b / 2;
    const auto expected = (((t + h) % b + b) % b) - h;
    if (reducer.direct(x) != expected || reducer.shifted(x) != expected ||
        reducer.signed_lkk(x) != expected || reducer.post_center(x) != expected ||
        reducer.conventional(x) != expected || reducer.percent(x) != expected ||
        reducer.adaptive<true>(x) != expected || reducer.adaptive<false>(x) != expected ||
        (t >= -h - b && t < b - h + b && reducer.correct(x) != expected)) {
        std::cerr << "T=" << t << ", B=" << b << ", expected=" << expected << '\n';
        throw std::runtime_error("centered reduction mismatch");
    }
}
} // namespace

int main() {
    for (auto invalid : {0U, 2147483648U, UINT32_MAX}) {
        try {
            static_cast<void>(centered_reducer(invalid));
            return 1;
        } catch (const std::invalid_argument &) {
        }
    }
    for (std::uint32_t b = 1; b <= 1024; ++b) {
        const centered_reducer reducer(b);
        for (int t = -4096; t <= 4096; ++t) {
            check(reducer, t, b);
        }
    }
    std::mt19937 rng(20261213);
    for (unsigned i = 0; i < 100000; ++i) {
        constexpr std::array edges{1U, 2U, 3U, 6U, 256U, 257U, 12289U,
                                   1073741824U, 2147483646U, 2147483647U};
        const auto b = i < edges.size() ? edges[i] :
            1U + static_cast<std::uint32_t>(rng() % INT32_MAX);
        const centered_reducer reducer(b);
        const std::int64_t d = b;
        const auto lo = -(d / 2);
        for (const auto point : {lo - d, lo, lo + d, lo + 2 * d}) {
            for (int delta = -1; delta <= 1; ++delta) {
                check(reducer, point + delta, d);
            }
        }
        check(reducer, INT32_MIN, d);
        check(reducer, INT32_MAX, d);
        check(reducer, std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(rng())), d);
    }
    std::cout << "Centered LKK: exhaustive small domain, dispatch boundaries and random moduli passed.\n";
}
