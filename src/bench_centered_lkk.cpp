#include "centered_lkk.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <iostream>
#include <random>
#include <string_view>
#include <vector>

namespace {
using namespace reist::paper;
using values = std::vector<std::int32_t>;
using clock_type = std::chrono::steady_clock;

constexpr std::size_t count = 65536;
constexpr int passes = 32;

template <auto Operation>
REIST_PAPER_NOINLINE void reduce(centered_reducer reducer,
                                 const values &input, values &output) {
    for (std::size_t i = 0; i < input.size(); ++i) {
        output[i] = (reducer.*Operation)(input[i]);
    }
}

using kernel_fn = void (*)(centered_reducer, const values &, values &);
struct path {
    const char *name;
    kernel_fn run;
};

constexpr std::array paths{
    path{"percent", reduce<&centered_reducer::percent>},
    path{"lkk", reduce<&centered_reducer::conventional>},
    path{"shifted", reduce<&centered_reducer::shifted>},
    path{"direct", reduce<&centered_reducer::direct>},
    path{"adaptive", reduce<&centered_reducer::adaptive<false>>},
    path{"adaptive_direct", reduce<&centered_reducer::adaptive<true>>},
    path{"signed_lkk", reduce<&centered_reducer::signed_lkk>},
    path{"post_center", reduce<&centered_reducer::post_center>},
    path{"static_reist", reduce<&centered_reducer::correct>},
};

void run(std::uint32_t modulus, std::string_view pattern) {
    const centered_reducer reducer(modulus);
    const std::int64_t b = modulus;
    const auto h = b / 2;
    std::mt19937 rng(20261213);
    values input(count), expected(count), output(count);
    std::size_t unchanged = 0;
    std::size_t corrected = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto next = [&]() { return static_cast<std::int64_t>(rng() % modulus) - h; };
        const auto a = next();
        const auto sum = a + next();
        const auto raw = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(rng()));
        std::int64_t t = raw;
        if (pattern == "canonical") {
            t = a;
        } else if (pattern == "sum" || (pattern == "mixed" && (rng() % 8) != 0)) {
            t = sum;
        } else if (pattern == "product16") {
            const auto left = static_cast<std::int64_t>(rng() % 65536) - 32768;
            const auto right = static_cast<std::int64_t>(rng() % 65536) - 32768;
            t = left * right;
        }
        input[i] = static_cast<std::int32_t>(t);
        expected[i] = static_cast<std::int32_t>(((t + h) % b + b) % b - h);
        if (t >= -h && t < b - h) {
            ++unchanged;
        } else if (t >= -h - b && t < b - h + b) {
            ++corrected;
        }
    }

    // Only the generator's contract can authorize a static single correction.
    const std::size_t n = pattern == "canonical" || pattern == "sum" ? paths.size() : paths.size() - 1;
    if (n == paths.size() && unchanged + corrected != count) {
        throw std::logic_error("static input outside correction range");
    }
    const auto measure = [&](const path &method) {
        const auto start = clock_type::now();
        for (int pass = 0; pass < passes; ++pass) {
            method.run(reducer, input, output);
            std::atomic_signal_fence(std::memory_order_seq_cst);
        }
        const auto stop = clock_type::now();
        if (output != expected) {
            throw std::runtime_error(method.name);
        }
        return std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start).count();
    };
    for (std::size_t i = 0; i < n; ++i) {
        measure(paths[i]);
    }
    // Williams orders, plus reversed rows for the odd number of methods.
    for (std::size_t trial = 0; trial < 2 * n; ++trial) {
        for (std::size_t pos = 0; pos < n; ++pos) {
            const auto j = trial < n ? pos : n - 1 - pos;
            const auto step = j % 2 == 0 ? n - j / 2 : (j + 1) / 2;
            const auto &method = paths[(trial + step) % n];
            const auto ns = measure(method);
            std::cout << b << ',' << pattern << ',' << trial << ',' << pos << ','
                      << method.name << ',' << count << ',' << passes << ','
                      << unchanged << ',' << corrected << ',' << count - unchanged - corrected
                      << ',' << ns << '\n';
        }
    }
}
} // namespace

int main() {
    std::cout << "modulus,pattern,trial,position,method,n,passes,unchanged,corrected,general,ns\n";
    for (const auto modulus : {1U, 256U, 257U, 12289U, 1000003U, 1000000007U, 2147483647U}) {
        for (const auto pattern : {"canonical", "sum", "mixed", "wide", "product16"}) {
            run(modulus, pattern);
        }
    }
}
