#include "core/ImageIo.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <ios>
#include <limits>

#include <opencv2/imgcodecs.hpp>

namespace slx {

namespace {

constexpr std::array<std::string_view, 8> lossless_extensions{".png", ".bmp", ".tif", ".tiff", ".ppm", ".pgm", ".pnm", ".pbm"};

}

std::string lowercase_extension(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension;
}

bool is_lossless_extension(const std::string& lowercase_extension) noexcept {
    return std::ranges::find(lossless_extensions, std::string_view{lowercase_extension}) != lossless_extensions.end();
}

Result<cv::Mat> load_image(const std::filesystem::path& path) {
    try {
        cv::Mat image = cv::imread(path.string(), cv::IMREAD_UNCHANGED);
        if (image.empty()) return failf(Errc::Image, "cannot read image '{}'", path.string());
        return image;
    } catch (const cv::Exception& e) {
        return failf(Errc::Image, "cannot read image '{}': {}", path.string(), e.what());
    }
}

Result<void> save_image(const std::filesystem::path& path, const cv::Mat& image) {
    const std::string extension = lowercase_extension(path);
    if (!is_lossless_extension(extension)) {
        return failf(Errc::Unsupported, "output format '{}' is lossy or unknown and would destroy the payload; use png, bmp or tiff",
                     extension.empty() ? std::string{"<none>"} : extension);
    }

    std::vector<int> compression_params;
    if (extension == ".png") {
    compression_params.push_back(cv::IMWRITE_PNG_COMPRESSION);
    compression_params.push_back(9);//0-9


    //compression_params.push_back(IMWRITE_PNG_STRATEGY);
   // compression_params.push_back(IMWRITE_PNG_STRATEGY_FILTERED);
  //  compression_params.push_back(IMWRITE_PNG_STRATEGY_HUFFMAN_ONLY);
   // compression_params.push_back(IMWRITE_PNG_STRATEGY_RLE);
    }

    try {
        if (!cv::imwrite(path.string(), image, compression_params)) return failf(Errc::Io, "cannot save output image '{}'", path.string());
    } catch (const cv::Exception& e) {
        return failf(Errc::Io, "cannot save output image '{}': {}", path.string(), e.what());
    }
    return {};
}

Result<Bytes> read_file(const std::filesystem::path& path) {
    std::ifstream in{path, std::ios::binary | std::ios::ate};
    if (!in) return failf(Errc::Io, "cannot open '{}'", path.string());
    const std::streamoff size = in.tellg();
    if (size < 0 || static_cast<std::uintmax_t>(size) > std::numeric_limits<std::size_t>::max() / 2U) {
        return failf(Errc::Io, "cannot determine size of '{}'", path.string());
    }
    in.seekg(0, std::ios::beg);
    Bytes data(static_cast<std::size_t>(size));
    if (!data.empty() && !in.read(reinterpret_cast<char*>(data.data()), size)) return failf(Errc::Io, "cannot read '{}'", path.string());
    return data;
}

Result<void> write_file(const std::filesystem::path& path, ByteView data, bool allow_overwrite) {
    const std::ios::openmode mode = std::ios::binary | std::ios::out | (allow_overwrite ? std::ios::trunc : std::ios::noreplace);
    std::ofstream out{path, mode};
    if (!out) return failf(Errc::Io, "cannot open output file '{}'{}", path.string(), allow_overwrite ? "" : " (exists?)");
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    out.close();
    if (!out) return failf(Errc::Io, "cannot write output file '{}'", path.string());
    return {};
}

}
