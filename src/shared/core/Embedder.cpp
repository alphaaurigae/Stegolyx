#include "core/Embedder.h"

#include <algorithm>

#include "core/Adaptive.h"
#include "core/BitIo.h"
#include "core/Carrier.h"
#include "core/Crypto.h"
#include "core/Permutation.h"

namespace slx {

namespace {

constexpr auto header_map = [](std::size_t group) noexcept { return group; };
constexpr auto sequential_map = [](std::size_t group) noexcept { return header_samples + group; };

template <class CarrierT>
Result<Header> read_header_from(const CarrierT& carrier) {
    if (carrier.samples() < header_samples) return fail(Errc::Format, "carrier too small to hold a stegolyx header");
    Bytes raw(header_bytes);
    read_bits(carrier, raw, 1, header_map);
    return decode_header(raw);
}

}

Result<EmbedReport> embed(cv::Mat& image, const Container& container, const EmbedOptions& options) {
    if (options.planes < 1 || options.planes > max_planes) return failf(Errc::Argument, "planes must be within 1..{}", max_planes);
    const bool keyed = !options.passphrase.empty();
    if (options.algorithm == Algorithm::RandomLsb && !keyed) return fail(Errc::Key, "random-lsb requires a passphrase");

    auto carrier = wrap_carrier(image);
    if (!carrier) return std::unexpected{std::move(carrier.error())};
    if (carrier->samples() <= header_samples) return fail(Errc::Capacity, "carrier too small to hold a stegolyx header");

    auto plain = serialize(container);
    if (!plain) return std::unexpected{std::move(plain.error())};

    const std::size_t stream_bytes = keyed ? plain->size() + crypto::seal_overhead : plain->size();
    const std::size_t available = carrier->samples() - header_samples;
    const std::size_t groups = groups_for(stream_bytes, options.planes);
    const std::size_t capacity = max_stream_bytes(carrier->samples(), options.planes);
    if (groups > available) {
        return failf(Errc::Capacity, "payload needs {} stream bytes but the carrier holds {} at {} plane(s)", stream_bytes, capacity,
                     options.planes);
    }

    Header header;
    header.algorithm = options.algorithm;
    header.planes = static_cast<std::uint8_t>(options.planes);
    header.flags = keyed ? flag_keyed : std::uint8_t{0};
    header.stream_bytes = stream_bytes;
    header.kdf = options.kdf;

    std::vector<std::uint8_t> complexity;
    if (options.algorithm == Algorithm::AdaptiveLsb) {
        complexity = complexity_map(carrier->as_const(), options.planes);
        const auto threshold = select_threshold(complexity, header_samples, groups);
        if (!threshold) return fail(Errc::Capacity, "adaptive-lsb: not enough textured samples for this payload");
        header.param = *threshold;
    }

    std::optional<crypto::Keys> keys;
    if (keyed) {
        crypto::random_bytes(header.salt);
        auto derived = crypto::Keys::derive(options.passphrase, header.salt, options.kdf);
        if (!derived) return std::unexpected{std::move(derived.error())};
        keys.emplace(std::move(*derived));
    }

    const Bytes header_raw = encode_header(header);
    Bytes sealed;
    ByteView stream{*plain};
    if (keyed) {
        auto result = crypto::seal(keys->aead(), ByteView{header_raw}.first(header_authenticated_bytes), *plain);
        if (!result) return std::unexpected{std::move(result.error())};
        sealed = std::move(*result);
        stream = sealed;
    }
    if (stream.size() != stream_bytes) return fail(Errc::Internal, "stream size mismatch");

    write_bits(*carrier, header_raw, 1, header_map);

    EmbedReport report;
    report.algorithm = options.algorithm;
    report.planes = options.planes;
    report.keyed = keyed;
    report.threshold = header.param;
    report.container_bytes = plain->size();
    report.stream_bytes = stream_bytes;
    report.samples_total = carrier->samples();
    report.samples_used = header_samples + groups;
    report.capacity_stream_bytes = capacity;

    switch (options.algorithm) {
        case Algorithm::Lsb:
            write_bits(*carrier, stream, options.planes, sequential_map);
            break;
        case Algorithm::RandomLsb: {
            const KeyedPermutation permutation{available, keys->permutation()};
            write_bits(*carrier, stream, options.planes, [&permutation](std::size_t group) noexcept {
                return header_samples + static_cast<std::size_t>(permutation(group));
            });
            report.samples_used = header_samples + groups;
            break;
        }
        case Algorithm::AdaptiveLsb: {
            AdaptiveMap map{complexity, header_samples, header.param};
            write_bits(*carrier, stream, options.planes, map);
            break;
        }
    }
    return report;
}

Result<Header> read_header(const cv::Mat& image) {
    auto carrier = wrap_carrier(image);
    if (!carrier) return std::unexpected{std::move(carrier.error())};
    return read_header_from(*carrier);
}

Result<Container> extract(const cv::Mat& image, const ExtractOptions& options) {
    auto carrier = wrap_carrier(image);
    if (!carrier) return std::unexpected{std::move(carrier.error())};

    auto header = read_header_from(*carrier);
    if (!header) return std::unexpected{std::move(header.error())};

    const std::size_t available = carrier->samples() - header_samples;
    const std::size_t capacity = max_stream_bytes(carrier->samples(), header->planes);
    if (header->stream_bytes > capacity) return fail(Errc::Format, "header declares more data than the carrier can hold");
    const auto stream_bytes = static_cast<std::size_t>(header->stream_bytes);
    const std::size_t groups = groups_for(stream_bytes, header->planes);
    if (groups > available) return fail(Errc::Format, "header declares more data than the carrier can hold");

    std::optional<crypto::Keys> keys;
    if (header->keyed()) {
        if (options.passphrase.empty()) return fail(Errc::Key, "this image is keyed: a passphrase is required");
        auto derived = crypto::Keys::derive(options.passphrase, header->salt, header->kdf);
        if (!derived) return std::unexpected{std::move(derived.error())};
        keys.emplace(std::move(*derived));
    }

    Bytes stream(stream_bytes);
    switch (header->algorithm) {
        case Algorithm::Lsb:
            read_bits(*carrier, stream, header->planes, sequential_map);
            break;
        case Algorithm::RandomLsb: {
            if (!keys) return fail(Errc::Key, "random-lsb requires a passphrase");
            const KeyedPermutation permutation{available, keys->permutation()};
            read_bits(*carrier, stream, header->planes, [&permutation](std::size_t group) noexcept {
                return header_samples + static_cast<std::size_t>(permutation(group));
            });
            break;
        }
        case Algorithm::AdaptiveLsb: {
            const std::vector<std::uint8_t> complexity = complexity_map(*carrier, header->planes);
            if (count_eligible(complexity, header_samples, header->param) < groups) {
                return fail(Errc::Format, "header threshold leaves too few eligible samples");
            }
            AdaptiveMap map{complexity, header_samples, header->param};
            read_bits(*carrier, stream, header->planes, map);
            break;
        }
    }

    if (!header->keyed()) return parse(stream);

    const Bytes header_raw = encode_header(*header);
    auto plain = crypto::open(keys->aead(), ByteView{header_raw}.first(header_authenticated_bytes), stream);
    if (!plain) return std::unexpected{std::move(plain.error())};
    return parse(*plain);
}

}
