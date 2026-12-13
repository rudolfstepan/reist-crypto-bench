#pragma once

#include "paper_addition.hpp"

#include <bit>
#include <stdexcept>

namespace reist::paper {

// Signed 32-bit inputs, modulus in [1, INT32_MAX]. Compute all constants once.
class centered_reducer {
public:
    explicit centered_reducer(std::uint32_t modulus)
        : d(validate(modulus)), h(d / 2), u(d - h), c(reciprocal(modulus)),
          signed_c(c + static_cast<std::uint64_t>(std::has_single_bit(modulus))) {}

    std::int32_t conventional(std::int32_t t) const noexcept {
        const auto r = static_cast<std::int32_t>(normalize_lkk(t, d_unsigned(), c));
        return r >= u ? r - d : r;
    }

    // LKK Theorem 2 with F=64 and floor(2^64/d)+1, followed by centering.
    std::int32_t signed_lkk(std::int32_t t) const noexcept {
        const auto low = signed_c * static_cast<std::uint64_t>(t);
        const auto mu = static_cast<std::int32_t>(high_product(low, d_unsigned()));
        return correct(t < 0 ? mu - d + 1 : mu);
    }

    // Isolate the effect of replacing unsigned high multiplication and
    // post-centering with signed high multiplication on exactly the same bits.
    std::int32_t post_center(std::int32_t t) const noexcept {
        const auto low = c * static_cast<std::uint64_t>(t) + bias;
        const auto r = static_cast<std::int32_t>(high_product(low, d_unsigned()));
        return r >= u ? r - d : r;
    }

    std::int32_t percent(std::int32_t t) const noexcept {
        const auto r = t % d;
        return correct(r);
    }

    // Shifting the magnitude by h (or u-1 after reflection) implements
    // the asymmetric tie rule without overflowing the 32-bit input.
    std::int32_t shifted(std::int32_t t) const noexcept {
        const auto bits = static_cast<std::uint32_t>(t);
        const auto magnitude = t < 0 ? 0U - bits : bits;
        const auto offset = t < 0 ? u - 1 : h;
        const auto x = magnitude + static_cast<std::uint32_t>(offset);
        const auto r = static_cast<std::int32_t>(direct_remainder(x, d_unsigned(), c));
        return t < 0 ? offset - r : r - offset;
    }

    // The bias bounds the reciprocal error in [0, 1/2) in residue units.
    // The sign bit therefore selects the negative half, including even ties.
    std::int32_t direct(std::int32_t t) const noexcept {
        const auto low = c * static_cast<std::uint64_t>(t) + bias;
        const auto y = std::bit_cast<std::int64_t>(low);
#if defined(__SIZEOF_INT128__)
        return static_cast<std::int32_t>((static_cast<__int128_t>(y) * d) >> 64);
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
        return static_cast<std::int32_t>(__mulh(y, d));
#else
        const auto carry = ((low & UINT32_MAX) * d_unsigned()) >> 32;
        const auto upper = (y >> 32) * d + static_cast<std::int64_t>(carry);
        return static_cast<std::int32_t>(upper >> 32);
#endif
    }

    // Precondition: -h-d <= t < u+d. Both bounds may exceed int32.
    std::int32_t correct(std::int32_t t) const noexcept {
        if (t >= u) {
            return t - d;
        }
        if (t < -h) {
            return t + d;
        }
        return t;
    }

    template <bool Direct>
    std::int32_t adaptive(std::int32_t t) const noexcept {
        if (t >= u) {
            const auto candidate = t - d;
            if (candidate < u) {
                return candidate;
            }
        } else if (t < -h) {
            const auto candidate = t + d;
            if (candidate >= -h) {
                return candidate;
            }
        } else {
            return t;
        }
        if constexpr (Direct) {
            return direct(t);
        } else {
            return conventional(t);
        }
    }

private:
    static std::int32_t validate(std::uint32_t modulus) {
        if (!modulus || modulus > INT32_MAX) {
            throw std::invalid_argument("expected 1 <= B <= INT32_MAX");
        }
        return static_cast<std::int32_t>(modulus);
    }

    std::uint32_t d_unsigned() const noexcept {
        return static_cast<std::uint32_t>(d);
    }

    static constexpr std::uint64_t bias = std::uint64_t{1} << 31;
    const std::int32_t d;
    const std::int32_t h;
    const std::int32_t u;
    const std::uint64_t c;
    const std::uint64_t signed_c;
};

} // namespace reist::paper
