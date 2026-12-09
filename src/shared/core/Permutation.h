#ifndef SLX_CORE_PERMUTATION_H
#define SLX_CORE_PERMUTATION_H

#include <cstdint>

#include "core/Crypto.h"

namespace slx {

class KeyedPermutation {
public:
    KeyedPermutation(std::uint64_t domain, const crypto::PermutationKey& key) noexcept;

    [[nodiscard]] std::uint64_t domain() const noexcept { return domain_; }
    [[nodiscard]] std::uint64_t operator()(std::uint64_t index) const noexcept;

private:
    [[nodiscard]] std::uint64_t feistel(std::uint64_t value) const noexcept;

    std::uint64_t domain_;
    std::uint64_t key0_;
    std::uint64_t key1_;
    unsigned right_bits_;
    std::uint64_t left_mask_;
    std::uint64_t right_mask_;
};

}

#endif
