#ifndef SLX_CORE_BITIO_H
#define SLX_CORE_BITIO_H

#include <cstddef>
#include <cstdint>

#include "core/Bytes.h"

namespace slx {

inline constexpr unsigned max_planes = 4;

[[nodiscard]] constexpr std::size_t groups_for(std::size_t bytes, unsigned planes) noexcept {
    return (bytes * 8U + planes - 1U) / planes;
}

template <class CarrierT, class Map>
void write_bits(CarrierT& carrier, ByteView data, unsigned planes, Map&& map) {
    const std::size_t total_bits = data.size() * 8U;
    std::size_t bit = 0;
    std::size_t group = 0;
    while (bit < total_bits) {
        std::uint32_t accumulator = 0;
        for (unsigned j = 0; j < planes; ++j, ++bit) {
            const std::uint32_t value = bit < total_bits ? (static_cast<std::uint32_t>(data[bit >> 3U]) >> (7U - (bit & 7U))) & 1U : 0U;
            accumulator = (accumulator << 1U) | value;
        }
        carrier.set_low(map(group++), planes, accumulator);
    }
}

template <class CarrierT, class Map>
void read_bits(const CarrierT& carrier, MutableBytes out, unsigned planes, Map&& map) {
    const std::size_t total_bits = out.size() * 8U;
    for (std::uint8_t& byte : out) byte = 0;
    std::size_t bit = 0;
    std::size_t group = 0;
    while (bit < total_bits) {
        const std::uint32_t accumulator = carrier.low(map(group++), planes);
        for (unsigned j = 0; j < planes; ++j, ++bit) {
            if (bit < total_bits) {
                const std::uint32_t value = (accumulator >> (planes - 1U - j)) & 1U;
                out[bit >> 3U] = static_cast<std::uint8_t>(out[bit >> 3U] | (value << (7U - (bit & 7U))));
            }
        }
    }
}

}

#endif
