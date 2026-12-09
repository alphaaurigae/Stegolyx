#ifndef SLX_CORE_SIPHASH_H
#define SLX_CORE_SIPHASH_H

#include <bit>
#include <cstdint>

namespace slx {

[[nodiscard]] constexpr std::uint64_t siphash24_u64(std::uint64_t k0, std::uint64_t k1, std::uint64_t message) noexcept {
    std::uint64_t v0 = k0 ^ 0x736f6d6570736575ULL;
    std::uint64_t v1 = k1 ^ 0x646f72616e646f6dULL;
    std::uint64_t v2 = k0 ^ 0x6c7967656e657261ULL;
    std::uint64_t v3 = k1 ^ 0x7465646279746573ULL;

    const auto round = [&]() constexpr noexcept {
        v0 += v1;
        v1 = std::rotl(v1, 13);
        v1 ^= v0;
        v0 = std::rotl(v0, 32);
        v2 += v3;
        v3 = std::rotl(v3, 16);
        v3 ^= v2;
        v0 += v3;
        v3 = std::rotl(v3, 21);
        v3 ^= v0;
        v2 += v1;
        v1 = std::rotl(v1, 17);
        v1 ^= v2;
        v2 = std::rotl(v2, 32);
    };

    v3 ^= message;
    round();
    round();
    v0 ^= message;

    const std::uint64_t last = std::uint64_t{8} << 56U;
    v3 ^= last;
    round();
    round();
    v0 ^= last;

    v2 ^= 0xffU;
    round();
    round();
    round();
    round();
    return v0 ^ v1 ^ v2 ^ v3;
}

}

#endif
