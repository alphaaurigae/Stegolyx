#ifndef OBFUSCATION_H
#define OBFUSCATION_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

namespace legacy {

struct ObfuscationEntry {
    char32_t plain;
    std::string_view encoded;
};

// ¯\_(ツ)_/¯
inline constexpr auto obfuscationMap = std::to_array<ObfuscationEntry>({
    {U' ', "\xF3\xA0\x80\xA0"}, {U'!', "\xF3\xA0\x80\xA1"}, {U'"', "\xF3\xA0\x80\xA2"}, {U'#', "\xF3\xA0\x80\xA3"},
    {U'$', "\xF3\xA0\x80\xA4"}, {U'%', "\xF3\xA0\x80\xA5"}, {U'&', "\xF3\xA0\x80\xA6"}, {U'\'', "\xF3\xA0\x80\xA7"},
    {U'(', "\xF3\xA0\x80\xA8"}, {U')', "\xF3\xA0\x80\xA9"}, {U'*', "\xF3\xA0\x80\xAA"}, {U'+', "\xF3\xA0\x80\xAB"},
    {U',', "\xF3\xA0\x80\xAC"}, {U'-', "\xF3\xA0\x80\xAD"}, {U'.', "\xF3\xA0\x80\xAE"}, {U'/', "\xF3\xA0\x80\xAF"},
    {U'0', "\xF3\xA0\x80\xB0"}, {U'1', "\xF3\xA0\x80\xB1"}, {U'2', "\xF3\xA0\x80\xB2"}, {U'3', "\xF3\xA0\x80\xB3"},
    {U'4', "\xF3\xA0\x80\xB4"}, {U'5', "\xF3\xA0\x80\xB5"}, {U'6', "\xF3\xA0\x80\xB6"}, {U'7', "\xF3\xA0\x80\xB7"},
    {U'8', "\xF3\xA0\x80\xB8"}, {U'9', "\xF3\xA0\x80\xB9"}, {U':', "\xF3\xA0\x80\xBA"}, {U';', "\xF3\xA0\x80\xBB"},
    {U'<', "\xF3\xA0\x80\xBC"}, {U'=', "\xF3\xA0\x80\xBD"}, {U'>', "\xF3\xA0\x80\xBE"}, {U'?', "\xF3\xA0\x80\xBF"},
    {U'@', "\xF3\xA0\x81\x80"}, {U'A', "\xF3\xA0\x81\x81"}, {U'B', "\xF3\xA0\x81\x82"}, {U'C', "\xF3\xA0\x81\x83"},
    {U'D', "\xF3\xA0\x81\x84"}, {U'E', "\xF3\xA0\x81\x85"}, {U'F', "\xF3\xA0\x81\x86"}, {U'G', "\xF3\xA0\x81\x87"},
    {U'H', "\xF3\xA0\x81\x88"}, {U'I', "\xF3\xA0\x81\x89"}, {U'J', "\xF3\xA0\x81\x8A"}, {U'K', "\xF3\xA0\x81\x8B"},
    {U'L', "\xF3\xA0\x81\x8C"}, {U'M', "\xF3\xA0\x81\x8D"}, {U'N', "\xF3\xA0\x81\x8E"}, {U'O', "\xF3\xA0\x81\x8F"},
    {U'P', "\xF3\xA0\x81\x90"}, {U'Q', "\xF3\xA0\x81\x91"}, {U'R', "\xF3\xA0\x81\x92"}, {U'S', "\xF3\xA0\x81\x93"},
    {U'T', "\xF3\xA0\x81\x94"}, {U'U', "\xF3\xA0\x81\x95"}, {U'V', "\xF3\xA0\x81\x96"}, {U'W', "\xF3\xA0\x81\x97"},
    {U'X', "\xF3\xA0\x81\x98"}, {U'Y', "\xF3\xA0\x81\x99"}, {U'Z', "\xF3\xA0\x81\x9A"}, {U'[', "\xF3\xA0\x81\x9B"},
    {U'\\', "\xF3\xA0\x81\x9C"}, {U']', "\xF3\xA0\x81\x9D"}, {U'^', "\xF3\xA0\x81\x9E"}, {U'_', "\xF3\xA0\x81\x9F"},
    {U'`', "\xF3\xA0\x81\xA0"}, {U'a', "\xF3\xA0\x81\xA1"}, {U'b', "\xF3\xA0\x81\xA2"}, {U'c', "\xF3\xA0\x81\xA3"},
    {U'd', "\xF3\xA0\x81\xA4"}, {U'e', "\xF3\xA0\x81\xA5"}, {U'f', "\xF3\xA0\x81\xA6"}, {U'g', "\xF3\xA0\x81\xA7"},
    {U'h', "\xF3\xA0\x81\xA8"}, {U'i', "\xF3\xA0\x81\xA9"}, {U'j', "\xF3\xA0\x81\xAA"}, {U'k', "\xF3\xA0\x81\xAB"},
    {U'l', "\xF3\xA0\x81\xAC"}, {U'm', "\xF3\xA0\x81\xAD"}, {U'n', "\xF3\xA0\x81\xAE"}, {U'o', "\xF3\xA0\x81\xAF"},
    {U'p', "\xF3\xA0\x81\xB0"}, {U'q', "\xF3\xA0\x81\xB1"}, {U'r', "\xF3\xA0\x81\xB2"}, {U's', "\xF3\xA0\x81\xB3"},
    {U't', "\xF3\xA0\x81\xB4"}, {U'u', "\xF3\xA0\x81\xB5"}, {U'v', "\xF3\xA0\x81\xB6"}, {U'w', "\xF3\xA0\x81\xB7"},
    {U'x', "\xF3\xA0\x81\xB8"}, {U'y', "\xF3\xA0\x81\xB9"}, {U'z', "\xF3\xA0\x81\xBA"}, {U'{', "\xF3\xA0\x81\xBB"},
    {U'|', "\xF3\xA0\x81\xBC"}, {U'}', "\xF3\xA0\x81\xBD"}, {U'~', "\xF3\xA0\x81\xBE"}, {U'\t', "\xF3\xA0\x81\xBF"},
    {U'\n', "\xF3\xA0\x82\x80"}, {U'\r', "\xF3\xA0\x82\x81"}, {U'€', "\xF3\xA0\x82\x82"}, {U'£', "\xF3\xA0\x82\x83"},
    {U'¥', "\xF3\xA0\x82\x84"}, {U'¢', "\xF3\xA0\x82\x85"}, {U'¤', "\xF3\xA0\x82\x86"}, {U'©', "\xF3\xA0\x82\x87"},
    {U'®', "\xF3\xA0\x82\x88"}, {U'™', "\xF3\xA0\x82\x89"}, {U'℠', "\xF3\xA0\x82\x8A"}, {U'°', "\xF3\xA0\x82\x8B"},
    {U'§', "\xF3\xA0\x82\x8C"}, {U'¶', "\xF3\xA0\x82\x8D"}, {U'±', "\xF3\xA0\x82\x8E"}, {U'×', "\xF3\xA0\x82\x8F"},
    {U'÷', "\xF3\xA0\x82\x90"}, {U'µ', "\xF3\xA0\x82\x91"}, {U'⁰', "\xF3\xA0\x82\x92"}, {U'¹', "\xF3\xA0\x82\x93"},
    {U'²', "\xF3\xA0\x82\x94"}, {U'³', "\xF3\xA0\x82\x95"}, {U'⁴', "\xF3\xA0\x82\x96"}, {U'⁵', "\xF3\xA0\x82\x97"},
    {U'⁶', "\xF3\xA0\x82\x98"}, {U'⁷', "\xF3\xA0\x82\x99"}, {U'⁸', "\xF3\xA0\x82\x9A"}, {U'⁹', "\xF3\xA0\x82\x9B"},
    {U'₀', "\xF3\xA0\x82\x9C"}, {U'₁', "\xF3\xA0\x82\x9D"}, {U'₂', "\xF3\xA0\x82\x9E"}, {U'₃', "\xF3\xA0\x82\x9F"},
    {U'₄', "\xF3\xA0\x82\xA0"}, {U'₅', "\xF3\xA0\x82\xA1"}, {U'₆', "\xF3\xA0\x82\xA2"}, {U'₇', "\xF3\xA0\x82\xA3"},
    {U'₈', "\xF3\xA0\x82\xA4"}, {U'₉', "\xF3\xA0\x82\xA5"}, {U'¼', "\xF3\xA0\x82\xA6"}, {U'½', "\xF3\xA0\x82\xA7"},
    {U'¾', "\xF3\xA0\x82\xA8"}, {U'†', "\xF3\xA0\x82\xA9"}, {U'‡', "\xF3\xA0\x82\xAA"}, {U'‰', "\xF3\xA0\x82\xAB"},
    {U'‱', "\xF3\xA0\x82\xAC"}, {U'«', "\xF3\xA0\x82\xAD"}, {U'»', "\xF3\xA0\x82\xAE"}, {U'‹', "\xF3\xA0\x82\xAF"},
    {U'›', "\xF3\xA0\x82\xB0"}, {U'„', "\xF3\xA0\x82\xB1"}, {U'“', "\xF3\xA0\x82\xB2"}, {U'”', "\xF3\xA0\x82\xB3"},
    {U'‘', "\xF3\xA0\x82\xB4"}, {U'’', "\xF3\xA0\x82\xB5"}, {U'‚', "\xF3\xA0\x82\xB6"}, {U'‐', "\xF3\xA0\x82\xB7"},
    {U'‑', "\xF3\xA0\x82\xB8"}, {U'‒', "\xF3\xA0\x82\xB9"}, {U'–', "\xF3\xA0\x82\xBA"}, {U'—', "\xF3\xA0\x82\xBB"},
    {U'―', "\xF3\xA0\x82\xBC"}, {U'…', "\xF3\xA0\x82\xBD"}, {U'·', "\xF3\xA0\x82\xBE"}, {U'•', "\xF3\xA0\x82\xBF"},
    {U'‣', "\xF3\xA0\x83\x80"}, {U'´', "\xF3\xA0\x83\x81"}, {U'¨', "\xF3\xA0\x83\x82"}, {U'¸', "\xF3\xA0\x83\x83"},
    {U'ˆ', "\xF3\xA0\x83\x84"}, {U'ˇ', "\xF3\xA0\x83\x85"}, {U'˘', "\xF3\xA0\x83\x86"}, {U'˚', "\xF3\xA0\x83\x87"},
    {U'˜', "\xF3\xA0\x83\x88"}, {U'¯', "\xF3\xA0\x83\x89"}, {U'˙', "\xF3\xA0\x83\x8A"}, {U'˝', "\xF3\xA0\x83\x8B"},
    {U'˛', "\xF3\xA0\x83\x8C"}, {U'ª', "\xF3\xA0\x83\x8D"}, {U'º', "\xF3\xA0\x83\x8E"}, {U'¡', "\xF3\xA0\x83\x8F"},
    {U'¿', "\xF3\xA0\x83\x90"}, {U'№', "\xF3\xA0\x83\x91"}, {U'℃', "\xF3\xA0\x83\x92"}, {U'℉', "\xF3\xA0\x83\x93"},
    {U'℗', "\xF3\xA0\x83\x94"}, {U'⁄', "\xF3\xA0\x83\x95"}, {U'⁺', "\xF3\xA0\x83\x96"}, {U'⁻', "\xF3\xA0\x83\x97"},
    {U'⁼', "\xF3\xA0\x83\x98"}, {U'⁽', "\xF3\xA0\x83\x99"}, {U'⁾', "\xF3\xA0\x83\x9A"}, {U'₊', "\xF3\xA0\x83\x9B"},
    {U'₋', "\xF3\xA0\x83\x9C"}, {U'₌', "\xF3\xA0\x83\x9D"}, {U'₍', "\xF3\xA0\x83\x9E"}, {U'₎', "\xF3\xA0\x83\x9F"}
});

inline constexpr auto forwardMap = [] {
    auto table = obfuscationMap;
    std::ranges::sort(table, {}, &ObfuscationEntry::plain);
    return table;
}();

inline constexpr auto reverseMap = [] {
    std::array<std::pair<std::string_view, char32_t>, obfuscationMap.size()> table{};
    for (std::size_t i = 0; i < obfuscationMap.size(); ++i) {
        table[i] = {obfuscationMap[i].encoded, obfuscationMap[i].plain};
    }
    std::ranges::sort(table, [](const auto &left, const auto &right) { return left.first < right.first; });
    return table;
}();

struct Utf8CodePoint {
    char32_t value;
    std::size_t length;
};

inline std::optional<Utf8CodePoint> decodeUtf8At(std::string_view text, std::size_t offset) noexcept {
    if (offset >= text.size()) return std::nullopt;

    const auto first = static_cast<std::uint8_t>(text[offset]);
    if (first <= 0x7FU) return Utf8CodePoint{first, 1U};

    std::size_t length = 0;
    char32_t value = 0;
    if (first >= 0xC2U && first <= 0xDFU) {
        length = 2U;
        value = static_cast<char32_t>(first & 0x1FU);
    } else if (first >= 0xE0U && first <= 0xEFU) {
        length = 3U;
        value = static_cast<char32_t>(first & 0x0FU);
    } else if (first >= 0xF0U && first <= 0xF4U) {
        length = 4U;
        value = static_cast<char32_t>(first & 0x07U);
    } else {
        return std::nullopt;
    }

    if (text.size() - offset < length) return std::nullopt;

    for (std::size_t i = 1U; i < length; ++i) {
        const auto next = static_cast<std::uint8_t>(text[offset + i]);
        if ((next & 0xC0U) != 0x80U) return std::nullopt;
        if (i == 1U) {
            if (first == 0xE0U && next < 0xA0U) return std::nullopt;
            if (first == 0xEDU && next > 0x9FU) return std::nullopt;
            if (first == 0xF0U && next < 0x90U) return std::nullopt;
            if (first == 0xF4U && next > 0x8FU) return std::nullopt;
        }
        value = static_cast<char32_t>((value << 6U) | static_cast<char32_t>(next & 0x3FU));
    }

    return Utf8CodePoint{value, length};
}

inline void appendUtf8(std::string &output, char32_t value) {
    if (value <= 0x7FU) {
        output.push_back(static_cast<char>(value));
    } else if (value <= 0x7FFU) {
        output.push_back(static_cast<char>(0xC0U | (value >> 6U)));
        output.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
    } else if (value <= 0xFFFFU) {
        output.push_back(static_cast<char>(0xE0U | (value >> 12U)));
        output.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3FU)));
        output.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
    } else {
        output.push_back(static_cast<char>(0xF0U | (value >> 18U)));
        output.push_back(static_cast<char>(0x80U | ((value >> 12U) & 0x3FU)));
        output.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3FU)));
        output.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
    }
}

inline std::string obfuscateText(std::string_view text) {
    std::string output;
    output.reserve(text.size());

    for (std::size_t offset = 0; offset < text.size();) {
        const auto decoded = decodeUtf8At(text, offset);
        if (!decoded) {
            output.push_back(text[offset]);
            ++offset;
            continue;
        }

        const auto it = std::ranges::lower_bound(forwardMap, decoded->value, {}, &ObfuscationEntry::plain);
        if (it != forwardMap.end() && it->plain == decoded->value) {
            output.append(it->encoded);
        } else {
            output.append(text.substr(offset, decoded->length));
        }
        offset += decoded->length;
    }

    return output;
}

inline std::string deobfuscateText(std::string_view text) {
    std::string output;
    output.reserve(text.size());

    for (std::size_t offset = 0; offset < text.size();) {
        const auto decoded = decodeUtf8At(text, offset);
        if (!decoded) {
            output.push_back(text[offset]);
            ++offset;
            continue;
        }

        const std::string_view sequence = text.substr(offset, decoded->length);
        const auto it = std::ranges::lower_bound(reverseMap, sequence, {}, &std::pair<std::string_view, char32_t>::first);
        if (it != reverseMap.end() && it->first == sequence) {
            appendUtf8(output, it->second);
        } else {
            output.append(sequence);
        }
        offset += decoded->length;
    }

    return output;
}

static_assert(std::ranges::all_of(obfuscationMap, [](const auto &entry) { return entry.encoded.size() == 4U; }));
static_assert(std::ranges::adjacent_find(forwardMap, [](const auto &left, const auto &right) { return left.plain == right.plain; }) == forwardMap.end());
static_assert(std::ranges::adjacent_find(reverseMap, [](const auto &left, const auto &right) { return left.first == right.first; }) == reverseMap.end());

}

#endif
