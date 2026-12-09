#include "core/Carrier.h"

#include <limits>

namespace slx {

Result<CarrierLayout> make_layout(const cv::Mat& mat, ChannelOrder order) {
    if (mat.empty() || mat.dims != 2 || mat.rows <= 0 || mat.cols <= 0) {
        return fail(Errc::Image, "carrier image is empty or not two-dimensional");
    }
    const int depth = mat.depth();
    if (depth != CV_8U && depth != CV_16U) {
        return fail(Errc::Unsupported, "only 8-bit and 16-bit integer carriers are supported");
    }
    const int channels = mat.channels();
    if (channels != 1 && channels != 3 && channels != 4) {
        return failf(Errc::Unsupported, "unsupported channel count {} (expected 1, 3 or 4)", channels);
    }
    if (!mat.isContinuous()) {
        return fail(Errc::Image, "carrier image is not stored contiguously");
    }

    CarrierLayout layout;
    layout.rows = static_cast<std::size_t>(mat.rows);
    layout.cols = static_cast<std::size_t>(mat.cols);
    layout.channels = static_cast<unsigned>(channels);
    layout.bytes_per_sample = depth == CV_8U ? 1U : 2U;

    std::size_t samples = 0;
    if (__builtin_mul_overflow(layout.rows, layout.cols, &samples) ||
        __builtin_mul_overflow(samples, static_cast<std::size_t>(layout.channels), &samples) ||
        samples > std::numeric_limits<std::size_t>::max() / 16U) {
        return fail(Errc::Image, "carrier image dimensions overflow");
    }
    layout.samples = samples;

    if (order == ChannelOrder::Canonical && channels >= 3) {
        layout.order = {2, 1, 0, 3};
    } else {
        layout.order = {0, 1, 2, 3};
    }
    return layout;
}

Result<Carrier> wrap_carrier(cv::Mat& mat, ChannelOrder order) {
    auto layout = make_layout(mat, order);
    if (!layout) return std::unexpected{std::move(layout.error())};
    return Carrier{std::span<std::uint8_t>{mat.data, layout->samples * layout->bytes_per_sample}, *layout};
}

Result<ConstCarrier> wrap_carrier(const cv::Mat& mat, ChannelOrder order) {
    auto layout = make_layout(mat, order);
    if (!layout) return std::unexpected{std::move(layout.error())};
    return ConstCarrier{std::span<const std::uint8_t>{mat.data, layout->samples * layout->bytes_per_sample}, *layout};
}

}
