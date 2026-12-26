#include "core/ImageIo.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <opencv2/imgcodecs.hpp>

namespace slx {

namespace {

constexpr std::size_t read_chunk_bytes = std::size_t{1} << 16U;

constexpr std::array<std::string_view, 8> lossless_extensions{".png", ".bmp", ".tif", ".tiff", ".ppm", ".pgm", ".pnm", ".pbm"};

class FileDescriptor {
public:
    explicit FileDescriptor(int fd) noexcept : fd_{fd} {}
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    FileDescriptor(FileDescriptor&&) = delete;
    FileDescriptor& operator=(FileDescriptor&&) = delete;
    ~FileDescriptor() {
        if (fd_ >= 0) ::close(fd_);
    }

    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] bool close() noexcept { return ::close(std::exchange(fd_, -1)) == 0; }

private:
    int fd_;
};

class TemporaryPath {
public:
    explicit TemporaryPath(std::string path) : path_{std::move(path)} {}
    TemporaryPath(const TemporaryPath&) = delete;
    TemporaryPath& operator=(const TemporaryPath&) = delete;
    TemporaryPath(TemporaryPath&&) = delete;
    TemporaryPath& operator=(TemporaryPath&&) = delete;
    ~TemporaryPath() {
        if (!path_.empty()) ::unlink(path_.c_str());
    }

    [[nodiscard]] const char* c_str() const noexcept { return path_.c_str(); }

private:
    std::string path_;
};

[[nodiscard]] std::string last_error_message() { return std::error_code{errno, std::generic_category()}.message(); }

[[nodiscard]] bool format_preserves(std::string_view extension, const cv::Mat& image) {
    const int depth = image.depth();
    const int channels = image.channels();
    const bool integer = depth == CV_8U || depth == CV_16U;
    const bool gray = channels == 1;
    const bool color = channels == 3;
    if (extension == ".png" || extension == ".tif" || extension == ".tiff") return integer && (gray || color || channels == 4);
    if (extension == ".bmp") return depth == CV_8U && (gray || color);
    if (extension == ".ppm") return integer && color;
    if (extension == ".pgm") return integer && gray;
    if (extension == ".pnm") return integer && (gray || color);
    if (extension == ".pbm") return depth == CV_8U && gray && cv::countNonZero((image != 0) & (image != 255)) == 0;
    return false;
}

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
    if (!format_preserves(extension, image)) {
        return failf(Errc::Unsupported, "'{}' cannot store this {}-channel {}-bit image without loss; use png or tiff", extension, image.channels(),
                     image.elemSize1() * 8U);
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
    std::error_code ec;
    if (std::filesystem::is_directory(path, ec)) return failf(Errc::Io, "'{}' is a directory", path.string());
    std::ifstream in{path, std::ios::binary};
    if (!in) return failf(Errc::Io, "cannot open '{}'", path.string());

    Bytes data;
    const auto hint = std::filesystem::file_size(path, ec);
    if (!ec && hint <= static_cast<std::uintmax_t>(data.max_size())) data.reserve(static_cast<std::size_t>(hint));

    std::array<char, read_chunk_bytes> chunk{};
    while (in) {
        in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const auto got = static_cast<std::size_t>(in.gcount());
        if (got > data.max_size() - data.size()) return failf(Errc::Io, "'{}' exceeds the maximum supported input size", path.string());
        const ByteView block{reinterpret_cast<const std::uint8_t*>(chunk.data()), got};
        data.insert(data.end(), block.begin(), block.end());
    }
    if (!in.eof()) return failf(Errc::Io, "cannot read '{}'", path.string());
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

Result<void> write_file_no_follow(const std::filesystem::path& path, ByteView data, bool allow_overwrite) {
    mode_t existing_mode = 0;
    bool preserve_mode = false;
    struct stat existing{};
    if (::lstat(path.c_str(), &existing) == 0) {
        if (!S_ISREG(existing.st_mode)) return failf(Errc::Io, "refusing to write non-regular output file '{}'", path.string());
        if (!allow_overwrite) return failf(Errc::Io, "output file '{}' already exists", path.string());
        existing_mode = existing.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO);
        preserve_mode = true;
    } else if (errno != ENOENT) {
        return failf(Errc::Io, "cannot inspect output file '{}': {}", path.string(), last_error_message());
    }

    const std::filesystem::path parent = path.has_parent_path() ? path.parent_path() : std::filesystem::path{"."};
    std::string pattern = (parent / ".slx-extract.XXXXXX").string();
    const int descriptor = ::mkstemp(pattern.data());
    if (descriptor < 0) return failf(Errc::Io, "cannot create temporary output for '{}': {}", path.string(), last_error_message());
    const TemporaryPath temporary{std::move(pattern)};
    FileDescriptor file{descriptor};
    const int descriptor_flags = ::fcntl(file.get(), F_GETFD);
    if (descriptor_flags < 0 || ::fcntl(file.get(), F_SETFD, descriptor_flags | FD_CLOEXEC) != 0) {
        return failf(Errc::Io, "cannot secure temporary output for '{}': {}", path.string(), last_error_message());
    }
    while (!data.empty()) {
        const ssize_t written = ::write(file.get(), data.data(), data.size());
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return failf(Errc::Io, "cannot write output file '{}': {}", path.string(), last_error_message());
        data = data.subspan(static_cast<std::size_t>(written));
    }
    if (preserve_mode && ::fchmod(file.get(), existing_mode) != 0) {
        return failf(Errc::Io, "cannot preserve permissions for '{}': {}", path.string(), last_error_message());
    }
    if (!file.close()) return failf(Errc::Io, "cannot write output file '{}': {}", path.string(), last_error_message());

    const int committed = allow_overwrite ? ::rename(temporary.c_str(), path.c_str()) : ::link(temporary.c_str(), path.c_str());
    if (committed != 0) return failf(Errc::Io, "cannot commit output file '{}': {}", path.string(), last_error_message());
    return {};
}

}
