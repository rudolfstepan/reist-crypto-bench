#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace reist::paper {

enum class method { percent, bounded, centered, lkk, hybrid, lkk_bounded };
enum class workload { serial, array, polynomial };

#if defined(_MSC_VER)
#define REIST_PAPER_NOINLINE __declspec(noinline)
#else
#define REIST_PAPER_NOINLINE __attribute__((noinline))
#endif

template <method Method>
using word =
    std::conditional_t<Method == method::centered || Method == method::hybrid,
                       std::int32_t, std::uint32_t>;

// Lemire, Kaser, Kurz (SPE 2689), F = 64. A divisor of one gives
// reciprocal zero by unsigned wraparound, hence zero for every remainder.
constexpr std::uint64_t reciprocal(std::uint32_t modulus) noexcept {
    return UINT64_MAX / modulus + 1;
}

// High 64 bits of a 64 x 32 bit product, including the carry from the low half.
inline std::uint32_t high_product(std::uint64_t low, std::uint32_t modulus) noexcept {
#if defined(__SIZEOF_INT128__)
    return static_cast<std::uint32_t>((static_cast<__uint128_t>(low) * modulus) >> 64);
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    return static_cast<std::uint32_t>(__umulh(low, modulus));
#else
    const auto carry = ((low & UINT32_MAX) * modulus) >> 32;
    return static_cast<std::uint32_t>(((low >> 32) * modulus + carry) >> 32);
#endif
}

inline std::uint32_t direct_remainder(std::uint32_t n, std::uint32_t modulus,
                                      std::uint64_t multiplier) noexcept {
    return high_product(multiplier * n, modulus);
}

inline std::uint32_t normalize_lkk(std::int32_t value, std::uint32_t modulus,
                                   std::uint64_t multiplier) noexcept {
    const auto bits = static_cast<std::uint32_t>(value);
    const auto magnitude = value < 0 ? 0U - bits : bits;
    const auto r = direct_remainder(magnitude, modulus, multiplier);
    return value < 0 && r != 0 ? modulus - r : r;
}

// Contract: 1 <= B <= INT32_MAX and both operands already reduced in their
// respective representation. Unsigned sums fit uint32; centered sums fit int32.
template <method Method, std::uint32_t FixedModulus = 0>
inline word<Method> add(word<Method> a, word<Method> b,
                        std::uint32_t runtime_modulus,
                        std::uint64_t multiplier) noexcept {
    static_assert(Method != method::hybrid && Method != method::lkk_bounded);
    constexpr bool centered = Method == method::centered;
    const auto modulus =
        static_cast<word<Method>>(FixedModulus == 0 ? runtime_modulus : FixedModulus);
    auto sum = static_cast<word<Method>>(a + b);
    if constexpr (Method == method::percent) {
        return sum % modulus;
    } else if constexpr (Method == method::lkk) {
        return direct_remainder(sum, modulus, multiplier);
    } else if constexpr (centered) {
        const auto lo = -(modulus / 2);
        const auto hi = modulus - modulus / 2;
        if (sum >= hi) {
            sum -= modulus;
        } else if (sum < lo) {
            sum += modulus;
        }
        return sum;
    } else {
        if (sum >= modulus) {
            sum -= modulus;
        }
        return sum;
    }
}

template <method Method, std::uint32_t FixedModulus = 0>
inline word<Method> add(word<Method> a, word<Method> b,
                        std::uint32_t runtime_modulus) noexcept {
    static_assert(Method != method::lkk, "LKK needs the precomputed multiplier");
    return add<Method, FixedModulus>(a, b, runtime_modulus, 0);
}

// All paths use the same loop structure and translation-unit ISA flags.
// Runtime and fixed-modulus instantiations are separate, non-inlined kernels.
template <method Method, std::uint32_t FixedModulus, workload Workload>
REIST_PAPER_NOINLINE void kernel(word<Method> *state, const word<Method> *steps,
                                 std::size_t count, std::size_t repetitions,
                                 std::uint32_t modulus,
                                 std::uint64_t multiplier) noexcept {
    if constexpr (Workload == workload::serial) {
        auto value = state[0];
        for (std::size_t repetition = 0; repetition < repetitions; ++repetition) {
            for (std::size_t i = 0; i < count; ++i) {
                value = add<Method, FixedModulus>(value, steps[i], modulus,
                                                  multiplier);
            }
        }
        state[0] = value;
    } else {
        for (std::size_t repetition = 0; repetition < repetitions; ++repetition) {
            for (std::size_t i = 0; i < count; ++i) {
                if constexpr (Workload == workload::polynomial) {
                    state[i] =
                        add<Method, FixedModulus>(steps[count + i], steps[i],
                                                  modulus, multiplier);
                } else {
                    state[i] = add<Method, FixedModulus>(state[i], steps[i],
                                                        modulus, multiplier);
                }
            }
            // Repeated polynomial stores must remain observable to the compiler.
#if defined(__GNUC__) || defined(__clang__)
            __asm__ __volatile__("" : : "g"(state) : "memory");
#elif defined(_MSC_VER)
            _ReadWriteBarrier();
#endif
        }
    }
}

} // namespace reist::paper
