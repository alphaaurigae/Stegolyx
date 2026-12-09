#include "core/Permutation.h"

#include <algorithm>
#include <bit>

#include "core/SipHash.h"

namespace slx {

namespace {

constexpr unsigned feistel_rounds = 8;

constexpr std::uint64_t load_le64(const std::uint8_t* bytes) noexcept {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(bytes[i]) << (8U * i);
    return value;
}

}

KeyedPermutation::KeyedPermutation(std::uint64_t domain, const crypto::PermutationKey& key) noexcept
    : domain_{std::max<std::uint64_t>(domain, 1)}, key0_{load_le64(key.data())}, key1_{load_le64(key.data() + 8)} {
    const auto bits = static_cast<unsigned>(std::bit_width(domain_ - 1));
    const unsigned left_bits = bits / 2U;
    right_bits_ = bits - left_bits;
    left_mask_ = (std::uint64_t{1} << left_bits) - 1U;
    right_mask_ = (std::uint64_t{1} << right_bits_) - 1U;
}

std::uint64_t KeyedPermutation::feistel(std::uint64_t value) const noexcept {
    std::uint64_t left = value >> right_bits_;
    std::uint64_t right = value & right_mask_;
    for (std::uint64_t round = 0; round < feistel_rounds; ++round) {
        const std::uint64_t tweak = round << 56U;
        if ((round & 1U) == 0U) {
            left ^= siphash24_u64(key0_, key1_, right | tweak) & left_mask_;
        } else {
            right ^= siphash24_u64(key0_, key1_, left | tweak) & right_mask_;
        }
    }
    return (left << right_bits_) | right;
}

std::uint64_t KeyedPermutation::operator()(std::uint64_t index) const noexcept {
    if (domain_ == 1) return 0;
    std::uint64_t value = index;
    do {
        value = feistel(value);
    } while (value >= domain_);
    return value;
}

}
