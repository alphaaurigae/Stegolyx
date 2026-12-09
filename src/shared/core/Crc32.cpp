#include "core/Crc32.h"

#include <array>

namespace slx {

namespace {

constexpr std::array<std::uint32_t, 256> make_table() noexcept {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t crc = i;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
        table[i] = crc;
    }
    return table;
}

constexpr auto crc_table = make_table();

}

std::uint32_t crc32(ByteView data, std::uint32_t previous) noexcept {
    std::uint32_t crc = ~previous;
    for (const std::uint8_t byte : data) {
        crc = crc_table[(crc ^ byte) & 0xFFU] ^ (crc >> 8U);
    }
    return ~crc;
}

}
