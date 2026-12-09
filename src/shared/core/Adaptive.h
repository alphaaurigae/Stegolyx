#ifndef SLX_CORE_ADAPTIVE_H
#define SLX_CORE_ADAPTIVE_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/Carrier.h"

namespace slx {

[[nodiscard]] std::vector<std::uint8_t> complexity_map(const ConstCarrier& carrier, unsigned planes);

[[nodiscard]] std::size_t count_eligible(std::span<const std::uint8_t> complexity, std::size_t first, std::uint8_t threshold) noexcept;

[[nodiscard]] std::optional<std::uint8_t> select_threshold(std::span<const std::uint8_t> complexity, std::size_t first, std::size_t groups) noexcept;

class AdaptiveMap {
public:
    AdaptiveMap(std::span<const std::uint8_t> complexity, std::size_t first, std::uint8_t threshold) noexcept
        : complexity_{complexity}, cursor_{first}, threshold_{threshold} {}

    [[nodiscard]] std::size_t operator()(std::size_t) noexcept {
        while (cursor_ < complexity_.size() && complexity_[cursor_] < threshold_) ++cursor_;
        const std::size_t chosen = cursor_ < complexity_.size() ? cursor_ : complexity_.size() - 1;
        ++cursor_;
        return chosen;
    }

private:
    std::span<const std::uint8_t> complexity_;
    std::size_t cursor_;
    std::uint8_t threshold_;
};

}

#endif
