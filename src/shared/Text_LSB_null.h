// LSB null byte (works somewhat but buggy appending chars to extracted text randomly.

#ifndef TEXT_LSB_NULL_H
#define TEXT_LSB_NULL_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

#include <opencv2/core.hpp>

#include "core/BitIo.h"
#include "core/Carrier.h"

namespace legacy::null_term {

constexpr bool isPrintable(unsigned char c) noexcept { return c >= 0x20U && c <= 0x7EU; }

inline slx::Result<void> embedTextLSB(cv::Mat &image, const std::string &text) {
    if (!std::ranges::all_of(text, [](char c) { return isPrintable(static_cast<unsigned char>(c)); })) {
        return slx::fail(slx::Errc::Argument, "legacy-null can only carry printable ASCII (0x20-0x7E)");
    }

    auto carrier = slx::wrap_carrier(image, slx::ChannelOrder::Native);
    if (!carrier) return std::unexpected{std::move(carrier.error())};

    if (text.size() >= carrier->samples() / 8U) {
        return slx::fail(slx::Errc::Capacity, "Text is too large to be embedded");
    }

    slx::Bytes framed(text.begin(), text.end());
    // termination character (NULL) eom
    framed.push_back(0);
    slx::write_bits(*carrier, framed, 1, [](std::size_t group) noexcept { return group; });
    return {};
}

inline slx::Result<std::string> extractTextLSB(const cv::Mat &image) {
    auto carrier = slx::wrap_carrier(image, slx::ChannelOrder::Native);
    if (!carrier) return std::unexpected{std::move(carrier.error())};

    std::string decodedText;
    for (std::size_t sample = 0; sample + 8U <= carrier->samples(); sample += 8U) {
        unsigned char currentChar = 0;
        for (std::size_t bit = 0; bit < 8U; ++bit) {
            currentChar = static_cast<unsigned char>((static_cast<std::uint32_t>(currentChar) << 1U) | carrier->low(sample + bit, 1));
        }

        if (currentChar == '\0') {
            break;
        }

        if (isPrintable(currentChar)) {  // Only printable characters
            decodedText += static_cast<char>(currentChar);
        } else {
            break;  // Stop if unprintable char
        }
    }

    return decodedText;
}

}

#endif
