#ifndef SLX_CORE_ERROR_H
#define SLX_CORE_ERROR_H

#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace slx {

enum class Errc : std::uint8_t {
    Argument,
    Io,
    Image,
    Capacity,
    Format,
    Checksum,
    Key,
    Crypto,
    Unsupported,
    Verify,
    Internal
};

[[nodiscard]] constexpr std::string_view to_string(Errc code) noexcept {
    switch (code) {
        case Errc::Argument: return "argument";
        case Errc::Io: return "io";
        case Errc::Image: return "image";
        case Errc::Capacity: return "capacity";
        case Errc::Format: return "format";
        case Errc::Checksum: return "checksum";
        case Errc::Key: return "key";
        case Errc::Crypto: return "crypto";
        case Errc::Unsupported: return "unsupported";
        case Errc::Verify: return "verify";
        case Errc::Internal: return "internal";
    }
    return "unknown";
}

struct Error {
    Errc code;
    std::string message;
};

template <class T>
using Result = std::expected<T, Error>;

[[nodiscard]] inline std::unexpected<Error> fail(Errc code, std::string message) {
    return std::unexpected<Error>{Error{code, std::move(message)}};
}

template <class... Args>
[[nodiscard]] std::unexpected<Error> failf(Errc code, std::format_string<Args...> fmt, Args&&... args) {
    return fail(code, std::format(fmt, std::forward<Args>(args)...));
}

}

#endif
