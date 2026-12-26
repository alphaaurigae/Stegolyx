#ifndef SLX_CORE_IMAGEIO_H
#define SLX_CORE_IMAGEIO_H

#include <filesystem>
#include <string>

#include <opencv2/core.hpp>

#include "core/Bytes.h"
#include "core/Error.h"

namespace slx {

[[nodiscard]] Result<cv::Mat> load_image(const std::filesystem::path& path);
[[nodiscard]] Result<void> save_image(const std::filesystem::path& path, const cv::Mat& image);
[[nodiscard]] Result<Bytes> read_file(const std::filesystem::path& path);
[[nodiscard]] Result<void> write_file(const std::filesystem::path& path, ByteView data, bool allow_overwrite);
[[nodiscard]] Result<void> write_file_no_follow(const std::filesystem::path& path, ByteView data, bool allow_overwrite);
[[nodiscard]] bool is_lossless_extension(const std::string& lowercase_extension) noexcept;
[[nodiscard]] std::string lowercase_extension(const std::filesystem::path& path);

}

#endif
