#include "core/Header.h"

#include <algorithm>

#include "core/Crc32.h"

namespace slx {

namespace {

constexpr std::array<std::uint8_t, 3> magic{'S', 'L', 'X'};

}

Bytes encode_header(const Header& header) {
    Bytes out;
    out.reserve(header_bytes);
    ByteWriter writer{out};
    writer.bytes(magic);
    writer.u8(format_version);
    writer.u8(static_cast<std::uint8_t>(header.algorithm));
    writer.u8(header.planes);
    writer.u8(header.flags);
    writer.u8(header.param);
    writer.u64(header.stream_bytes);
    writer.bytes(header.salt);
    writer.u8(static_cast<std::uint8_t>(header.kdf));
    writer.u8(0);
    writer.u8(0);
    writer.u8(0);
    writer.u32(crc32(ByteView{out}));
    return out;
}

Result<Header> decode_header(ByteView bytes) {
    if (bytes.size() != header_bytes) return fail(Errc::Format, "header has wrong size");
    if (!std::equal(magic.begin(), magic.end(), bytes.begin()) || bytes[3] != format_version) {
        return fail(Errc::Format, "no stegolyx header found");
    }

    ByteReader reader{bytes.subspan(header_authenticated_bytes)};
    auto stored = reader.u32();
    if (!stored) return std::unexpected{std::move(stored.error())};
    if (*stored != crc32(bytes.first(header_authenticated_bytes))) {
        return fail(Errc::Checksum, "stegolyx header checksum mismatch");
    }

    ByteReader fields{bytes.subspan(4, header_authenticated_bytes - 4)};
    Header header;
    const auto algorithm = fields.u8();
    const auto planes = fields.u8();
    const auto flags = fields.u8();
    const auto param = fields.u8();
    const auto stream = fields.u64();
    const auto salt = fields.bytes(salt_bytes);
    const auto kdf = fields.u8();
    const auto reserved = fields.bytes(3);
    if (!algorithm || !planes || !flags || !param || !stream || !salt || !kdf || !reserved) {
        return fail(Errc::Format, "malformed header");
    }

    if (*algorithm < 1 || *algorithm > 3) return failf(Errc::Unsupported, "unknown algorithm id {}", *algorithm);
    if (*planes < 1 || *planes > 4) return failf(Errc::Format, "invalid plane count {}", *planes);
    if ((*flags & ~flag_keyed) != 0) return failf(Errc::Unsupported, "unknown header flags 0x{:02x}", *flags);
    if (*kdf > 2) return failf(Errc::Unsupported, "unknown kdf level {}", *kdf);
    if (!std::ranges::all_of(*reserved, [](std::uint8_t b) { return b == 0; })) {
        return fail(Errc::Format, "reserved header bytes are not zero");
    }

    header.algorithm = static_cast<Algorithm>(*algorithm);
    header.planes = *planes;
    header.flags = *flags;
    header.param = *param;
    header.stream_bytes = *stream;
    std::ranges::copy(*salt, header.salt.begin());
    header.kdf = static_cast<KdfLevel>(*kdf);

    if (header.algorithm == Algorithm::RandomLsb && !header.keyed()) {
        return fail(Errc::Format, "random-lsb header without key flag");
    }
    return header;
}

std::optional<Algorithm> parse_algorithm(std::string_view name) noexcept {
    if (name == "lsb") return Algorithm::Lsb;
    if (name == "random-lsb") return Algorithm::RandomLsb;
    if (name == "adaptive-lsb") return Algorithm::AdaptiveLsb;
    return std::nullopt;
}

std::string_view to_string(Algorithm algorithm) noexcept {
    switch (algorithm) {
        case Algorithm::Lsb: return "lsb";
        case Algorithm::RandomLsb: return "random-lsb";
        case Algorithm::AdaptiveLsb: return "adaptive-lsb";
    }
    return "unknown";
}

std::optional<KdfLevel> parse_kdf_level(std::string_view name) noexcept {
    if (name == "interactive") return KdfLevel::Interactive;
    if (name == "moderate") return KdfLevel::Moderate;
    if (name == "sensitive") return KdfLevel::Sensitive;
    return std::nullopt;
}

std::string_view to_string(KdfLevel level) noexcept {
    switch (level) {
        case KdfLevel::Interactive: return "interactive";
        case KdfLevel::Moderate: return "moderate";
        case KdfLevel::Sensitive: return "sensitive";
    }
    return "unknown";
}

}
