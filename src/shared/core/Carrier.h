#ifndef SLX_CORE_CARRIER_H
#define SLX_CORE_CARRIER_H

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include <opencv2/core.hpp>

#include "core/Error.h"

namespace slx {

enum class ChannelOrder : std::uint8_t { Canonical, Native };

struct CarrierLayout {
    std::size_t rows{};
    std::size_t cols{};
    unsigned channels{};
    unsigned bytes_per_sample{};
    std::size_t samples{};
    std::array<std::uint8_t, 4> order{};
};

[[nodiscard]] Result<CarrierLayout> make_layout(const cv::Mat& mat, ChannelOrder order);

template <class Byte>
class BasicCarrier {
public:
    static constexpr bool writable = !std::is_const_v<Byte>;

    BasicCarrier(std::span<Byte> data, const CarrierLayout& layout) noexcept
        : data_{data},
          layout_{layout},
          low_{std::endian::native == std::endian::little ? 0U : layout.bytes_per_sample - 1U},
          high_{layout.bytes_per_sample - 1U - low_} {}

    [[nodiscard]] BasicCarrier<const std::remove_const_t<Byte>> as_const() const noexcept {
        return BasicCarrier<const std::remove_const_t<Byte>>{std::span<const std::remove_const_t<Byte>>{data_}, layout_};
    }

    [[nodiscard]] std::size_t samples() const noexcept { return layout_.samples; }
    [[nodiscard]] std::size_t rows() const noexcept { return layout_.rows; }
    [[nodiscard]] std::size_t cols() const noexcept { return layout_.cols; }
    [[nodiscard]] unsigned channels() const noexcept { return layout_.channels; }
    [[nodiscard]] unsigned depth_bits() const noexcept { return layout_.bytes_per_sample * 8U; }

    [[nodiscard]] std::uint32_t low(std::size_t sample, unsigned planes) const noexcept {
        return data_[low_offset(sample)] & mask(planes);
    }

    void set_low(std::size_t sample, unsigned planes, std::uint32_t bits) noexcept
        requires writable
    {
        const std::uint32_t m = mask(planes);
        Byte& slot = data_[low_offset(sample)];
        slot = static_cast<std::uint8_t>((slot & ~m) | (bits & m));
    }

    [[nodiscard]] std::uint32_t stable(std::size_t sample, unsigned planes) const noexcept {
        const std::size_t idx = index_of(sample);
        if (layout_.bytes_per_sample == 1U) return static_cast<std::uint32_t>(data_[idx]) >> planes;
        return data_[idx * layout_.bytes_per_sample + high_];
    }

    [[nodiscard]] std::uint32_t stable_at(std::size_t pixel, unsigned channel, unsigned planes) const noexcept {
        const std::size_t idx = pixel * layout_.channels + layout_.order[channel];
        if (layout_.bytes_per_sample == 1U) return static_cast<std::uint32_t>(data_[idx]) >> planes;
        return data_[idx * layout_.bytes_per_sample + high_];
    }

    [[nodiscard]] std::uint32_t value(std::size_t sample) const noexcept {
        const std::size_t idx = index_of(sample);
        if (layout_.bytes_per_sample == 1U) return data_[idx];
        const std::size_t base = idx * layout_.bytes_per_sample;
        return (static_cast<std::uint32_t>(data_[base + high_]) << 8U) | data_[base + low_];
    }

private:
    [[nodiscard]] static constexpr std::uint32_t mask(unsigned planes) noexcept { return (1U << planes) - 1U; }

    [[nodiscard]] std::size_t index_of(std::size_t sample) const noexcept {
        const std::size_t pixel = sample / layout_.channels;
        const std::size_t channel = sample - pixel * layout_.channels;
        return pixel * layout_.channels + layout_.order[channel];
    }

    [[nodiscard]] std::size_t low_offset(std::size_t sample) const noexcept {
        return index_of(sample) * layout_.bytes_per_sample + low_;
    }

    std::span<Byte> data_;
    CarrierLayout layout_;
    std::size_t low_;
    std::size_t high_;
};

using Carrier = BasicCarrier<std::uint8_t>;
using ConstCarrier = BasicCarrier<const std::uint8_t>;

[[nodiscard]] Result<Carrier> wrap_carrier(cv::Mat& mat, ChannelOrder order = ChannelOrder::Canonical);
[[nodiscard]] Result<ConstCarrier> wrap_carrier(const cv::Mat& mat, ChannelOrder order = ChannelOrder::Canonical);
Result<ConstCarrier> wrap_carrier(cv::Mat&& mat, ChannelOrder order = ChannelOrder::Canonical) = delete;

}

#endif
