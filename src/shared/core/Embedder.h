#ifndef SLX_CORE_EMBEDDER_H
#define SLX_CORE_EMBEDDER_H

#include <cstddef>
#include <cstdint>
#include <string>

#include <opencv2/core.hpp>

#include "core/Container.h"
#include "core/Header.h"

namespace slx {

struct EmbedOptions {
    Algorithm algorithm{Algorithm::Lsb};
    unsigned planes{1};
    std::string passphrase;
    KdfLevel kdf{KdfLevel::Interactive};
};

struct ExtractOptions {
    std::string passphrase;
};

struct EmbedReport {
    Algorithm algorithm{Algorithm::Lsb};
    unsigned planes{1};
    bool keyed{false};
    std::uint8_t threshold{0};
    std::size_t container_bytes{0};
    std::size_t stream_bytes{0};
    std::size_t samples_total{0};
    std::size_t samples_used{0};
    std::size_t capacity_stream_bytes{0};
};

[[nodiscard]] constexpr std::size_t max_stream_bytes(std::size_t samples, unsigned planes) noexcept {
    return samples > header_samples ? ((samples - header_samples) * planes) / 8U : 0U;
}

[[nodiscard]] Result<EmbedReport> embed(cv::Mat& image, const Container& container, const EmbedOptions& options);
[[nodiscard]] Result<Header> read_header(const cv::Mat& image);
[[nodiscard]] Result<Container> extract(const cv::Mat& image, const ExtractOptions& options);

}

#endif
