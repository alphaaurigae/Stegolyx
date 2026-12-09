#include "core/Adaptive.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace slx {

std::vector<std::uint8_t> complexity_map(const ConstCarrier& carrier, unsigned planes) {
    const std::size_t rows = carrier.rows();
    const std::size_t cols = carrier.cols();
    const unsigned channels = carrier.channels();

    const auto difference = [&](std::uint32_t center, std::size_t pixel, unsigned c) noexcept {
        return std::abs(static_cast<std::int32_t>(center) - static_cast<std::int32_t>(carrier.stable_at(pixel, c, planes)));
    };

    std::vector<std::uint8_t> map(carrier.samples());
    std::size_t pixel = 0;
    for (std::size_t y = 0; y < rows; ++y) {
        for (std::size_t x = 0; x < cols; ++x, ++pixel) {
            for (unsigned c = 0; c < channels; ++c) {
                const std::uint32_t center = carrier.stable_at(pixel, c, planes);
                std::int32_t accumulated = 0;
                if (x > 0) accumulated += difference(center, pixel - 1, c);
                if (x + 1 < cols) accumulated += difference(center, pixel + 1, c);
                if (y > 0) accumulated += difference(center, pixel - cols, c);
                if (y + 1 < rows) accumulated += difference(center, pixel + cols, c);
                map[(pixel * channels) + c] = static_cast<std::uint8_t>(std::min(accumulated, 255));
            }
        }
    }
    return map;
}

std::size_t count_eligible(std::span<const std::uint8_t> complexity, std::size_t first, std::uint8_t threshold) noexcept {
    if (first >= complexity.size()) return 0;
    return static_cast<std::size_t>(std::count_if(complexity.begin() + static_cast<std::ptrdiff_t>(first), complexity.end(),
                                                  [threshold](std::uint8_t value) { return value >= threshold; }));
}

std::optional<std::uint8_t> select_threshold(std::span<const std::uint8_t> complexity, std::size_t first, std::size_t groups) noexcept {
    if (first >= complexity.size()) return groups == 0 ? std::optional<std::uint8_t>{0} : std::nullopt;

    std::array<std::size_t, 256> histogram{};
    for (std::size_t i = first; i < complexity.size(); ++i) ++histogram[complexity[i]];

    std::size_t eligible = 0;
    for (int threshold = 255; threshold >= 0; --threshold) {
        eligible += histogram[static_cast<std::size_t>(threshold)];
        if (eligible >= groups) {
            return static_cast<std::uint8_t>(threshold);
        }
    }
    return std::nullopt;
}

}
