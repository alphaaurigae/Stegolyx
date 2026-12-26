#ifndef TEXT_LSB_START_END_H
#define TEXT_LSB_START_END_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

#include <opencv2/core.hpp>

#include "core/BitIo.h"
#include "core/Carrier.h"
#include "obv.h"

namespace legacy::start_end {

inline constexpr std::array<std::uint8_t, 2> startMarker{0x20, 0x2E};
inline constexpr std::array<std::uint8_t, 2> endMarker{0xC2, 0xAD};
inline constexpr std::size_t lengthBytes = 4;

class BitReader {
public:
    explicit BitReader(const slx::ConstCarrier &carrier) noexcept : carrier_{&carrier} {}

    [[nodiscard]] std::size_t remainingBytes() const noexcept { return (carrier_->samples() - bitIndex_) / 8U; }

    [[nodiscard]] slx::Result<std::uint8_t> readByte() {
        if (remainingBytes() == 0) return slx::fail(slx::Errc::Format, "Text length decoding error.");
        std::uint8_t currentChar = 0;
        for (std::size_t i = 0; i < 8U; ++i, ++bitIndex_) {
            currentChar = static_cast<std::uint8_t>((static_cast<std::uint32_t>(currentChar) << 1U) | carrier_->low(bitIndex_, 1));
        }
        return currentChar;
    }

private:
    const slx::ConstCarrier *carrier_;
    std::size_t bitIndex_{0};
};

inline slx::Result<void> embedTextLSB(cv::Mat &image, const std::string &text) {
    auto carrier = slx::wrap_carrier(image, slx::ChannelOrder::Native);
    if (!carrier) return std::unexpected{std::move(carrier.error())};

    const std::string obfuscatedText = legacy::obfuscateText(text);
    if (legacy::deobfuscateText(obfuscatedText) != text) {
        return slx::fail(slx::Errc::Unsupported, "legacy-startend cannot carry Unicode tag characters U+E0020..U+E00DF (e.g. subdivision flag emoji)");
    }
    if (obfuscatedText.size() > std::numeric_limits<std::uint32_t>::max()) {
        return slx::fail(slx::Errc::Capacity, "Insufficient image capacity for embedding text.");
    }
    const auto obfuscatedTextSize = static_cast<std::uint32_t>(obfuscatedText.size());
    const std::size_t frameBytes = startMarker.size() + lengthBytes + obfuscatedText.size() + endMarker.size();
    if (frameBytes > carrier->samples() / 8U) {
        return slx::fail(slx::Errc::Capacity, "Insufficient image capacity for embedding text.");
    }

    slx::Bytes frame;
    frame.reserve(frameBytes);
    frame.insert(frame.end(), startMarker.begin(), startMarker.end());
    for (int i = 3; i >= 0; --i) {
        frame.push_back(static_cast<std::uint8_t>((obfuscatedTextSize >> (static_cast<unsigned>(i) * 8U)) & 0xFFU));
    }
    frame.insert(frame.end(), obfuscatedText.begin(), obfuscatedText.end());
    frame.insert(frame.end(), endMarker.begin(), endMarker.end());

    slx::write_bits(*carrier, frame, 1, [](std::size_t group) noexcept { return group; });
    return {};
}

inline slx::Result<std::string> extractTextLSB(const cv::Mat &image) {
    auto carrier = slx::wrap_carrier(image, slx::ChannelOrder::Native);
    if (!carrier) return std::unexpected{std::move(carrier.error())};
    BitReader reader{*carrier};

    for (const std::uint8_t markerChar : startMarker) {
        const auto currentChar = reader.readByte();
        if (!currentChar) return std::unexpected{std::move(currentChar.error())};
        if (*currentChar != markerChar) return slx::fail(slx::Errc::Format, "Start marker mismatch.");
    }

    std::uint32_t textLength = 0;
    for (std::size_t i = 0; i < lengthBytes; ++i) {
        const auto currentChar = reader.readByte();
        if (!currentChar) return std::unexpected{std::move(currentChar.error())};
        textLength = (textLength << 8U) | *currentChar;
    }

    if (textLength > reader.remainingBytes() || reader.remainingBytes() - textLength < endMarker.size()) {
        return slx::fail(slx::Errc::Format, "Text length decoding error.");
    }

    std::string decodedText;
    decodedText.reserve(textLength);
    for (std::uint32_t i = 0; i < textLength; ++i) {
        const auto currentChar = reader.readByte();
        if (!currentChar) return std::unexpected{std::move(currentChar.error())};
        decodedText.push_back(static_cast<char>(*currentChar));
    }

    for (const std::uint8_t markerChar : endMarker) {
        const auto currentChar = reader.readByte();
        if (!currentChar) return std::unexpected{std::move(currentChar.error())};
        if (*currentChar != markerChar) return slx::fail(slx::Errc::Format, "End marker mismatch.");
    }

    return legacy::deobfuscateText(decodedText);
}

}

#endif
