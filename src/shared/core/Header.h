#ifndef SLX_CORE_HEADER_H
#define SLX_CORE_HEADER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "core/Bytes.h"

namespace slx {

enum class Algorithm : std::uint8_t { Lsb = 1, RandomLsb = 2, AdaptiveLsb = 3 };

enum class KdfLevel : std::uint8_t { Interactive = 0, Moderate = 1, Sensitive = 2 };

inline constexpr std::size_t header_bytes = 40;
inline constexpr std::size_t header_samples = header_bytes * 8U;
inline constexpr std::size_t header_authenticated_bytes = 36;
inline constexpr std::uint8_t format_version = 1;
inline constexpr std::uint8_t flag_keyed = 0x01;
inline constexpr std::size_t salt_bytes = 16;

struct Header {
    Algorithm algorithm{Algorithm::Lsb};
    std::uint8_t planes{1};
    std::uint8_t flags{0};
    std::uint8_t param{0};
    std::uint64_t stream_bytes{0};
    std::array<std::uint8_t, salt_bytes> salt{};
    KdfLevel kdf{KdfLevel::Interactive};

    [[nodiscard]] bool keyed() const noexcept { return (flags & flag_keyed) != 0; }
    friend bool operator==(const Header&, const Header&) = default;
};

[[nodiscard]] Bytes encode_header(const Header& header);
[[nodiscard]] Result<Header> decode_header(ByteView bytes);

[[nodiscard]] std::optional<Algorithm> parse_algorithm(std::string_view name) noexcept;
[[nodiscard]] std::string_view to_string(Algorithm algorithm) noexcept;
[[nodiscard]] std::optional<KdfLevel> parse_kdf_level(std::string_view name) noexcept;
[[nodiscard]] std::string_view to_string(KdfLevel level) noexcept;

}

#endif
