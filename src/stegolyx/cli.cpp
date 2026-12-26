#include "cli.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <sys/stat.h>
#include <vector>

#include <opencv2/imgcodecs.hpp>

#include "Image_LSB.h"
#include "Text_LSB_null.h"
#include "Text_LSB_start-end.h"
#include "core/Analysis.h"
#include "core/Crypto.h"
#include "core/Embedder.h"
#include "core/ImageIo.h"

namespace slx::cli {

namespace {

namespace fs = std::filesystem;

constexpr std::string_view usage_text =
    "Usage:\n"
    "  [ENCRYPT]"
    "  stegolyx -mode text|image|binary|multi -method <method> -i <cover> -o <out.png> [entries] [options]\n"
    "  [DECRYPT]"
    "  stegolyx -d -i <stego> [-o <file|dir>] [-method <method>] [-k <passphrase>]\n"
    "  stegolyx -mode info -i <image>\n"
    "  stegolyx -mode analyze -i <stego> [-ref <cover>]\n"
    "\n"
    "Methods:\n"
    "  lsb (default)    sequential LSB, binary container\n"
    "  random-lsb       keyed pseudo-random LSB positions (needs -k / -kf)\n"
    "  adaptive-lsb     LSB only in textured regions\n"
    "  legacy-null      old null-terminated printable ASCII text\n"
    "  legacy-startend  old start/end marker text with obfuscation table\n"
    "  legacy-image     old image-in-image 1-bit placeholder\n"
    "\n"
    "Entries (repeatable, order preserved):\n"
    "  -t <text>        text entry\n"
    "  -tf <file>       text entry from file\n"
    "  -fg <image>      image entry (original encoded file bytes are kept)\n"
    "  -f <file>        binary entry\n"
    "\n"
    "Options:\n"
    "  -bits <1..4>     LSB planes per sample (default 1)\n"
    "  -k <pass>        passphrase (enables authenticated encryption)\n"
    "  -kf <file>       read passphrase from file (STEGOLYX_PASSPHRASE env is also honoured)\n"
    "  -kdf <level>     interactive (default) | moderate | sensitive\n"
    "  -ref <image>     cover image for -mode analyze\n"
    "  -force           overwrite existing files when extracting into a directory\n"
    "  -noverify        skip the read-back verification after embedding\n"
    "  -v               verbose report\n"
    "  -h, -help        this help\n";

enum class SourceKind : std::uint8_t { Text, TextFile, ImageFile, BinaryFile };

struct Source {
    SourceKind kind;
    std::string value;
};

struct Options {
    std::string mode;
    std::string method{"lsb"};
    fs::path input;
    fs::path output;
    fs::path reference;
    std::vector<Source> sources;
    std::string passphrase;
    std::optional<fs::path> key_file;
    KdfLevel kdf{KdfLevel::Interactive};
    unsigned planes{1};
    bool extract{false};
    bool help{false};
    bool force{false};
    bool verify{true};
    bool verbose{false};
};

[[nodiscard]] Result<unsigned> parse_unsigned(std::string_view text) {
    unsigned value = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size()) return failf(Errc::Argument, "invalid number '{}'", text);
    return value;
}

[[nodiscard]] Result<Options> parse_arguments(std::span<const std::string_view> args) {
    Options options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        const bool has_value = i + 1 < args.size();
        const auto value = [&]() -> std::string { return std::string{args[++i]}; };

        if (arg == "-mode" && has_value) options.mode = value();
        else if (arg == "-i" && has_value) options.input = value();
        else if (arg == "-o" && has_value) options.output = value();
        else if (arg == "-fg" && has_value) options.sources.push_back({SourceKind::ImageFile, value()});
        else if (arg == "-t" && has_value) options.sources.push_back({SourceKind::Text, value()});
        else if (arg == "-tf" && has_value) options.sources.push_back({SourceKind::TextFile, value()});
        else if (arg == "-f" && has_value) options.sources.push_back({SourceKind::BinaryFile, value()});
        else if (arg == "-d") options.extract = true;
        else if (arg == "-method" && has_value) options.method = value();
        else if (arg == "-k" && has_value) {
            options.passphrase = value();
            if (options.passphrase.empty()) return fail(Errc::Key, "-k needs a non-empty passphrase");
        }
        else if (arg == "-kf" && has_value) options.key_file = fs::path{value()};
        else if (arg == "-ref" && has_value) options.reference = value();
        else if (arg == "-kdf" && has_value) {
            const auto level = parse_kdf_level(value());
            if (!level) return fail(Errc::Argument, "Unknown or malformed argument: -kdf (interactive|moderate|sensitive)");
            options.kdf = *level;
        } else if (arg == "-bits" && has_value) {
            const auto planes = parse_unsigned(value());
            if (!planes) return std::unexpected{planes.error()};
            options.planes = *planes;
        } else if (arg == "-force") options.force = true;
        else if (arg == "-noverify") options.verify = false;
        else if (arg == "-v") options.verbose = true;
        else if (arg == "-h" || arg == "-help" || arg == "--help") options.help = true;
        else return failf(Errc::Argument, "Unknown or malformed argument: {}", arg);
    }
    return options;
}

[[nodiscard]] Result<void> resolve_passphrase(Options& options) {
    if (!options.passphrase.empty()) return {};
    if (options.key_file) {
        auto raw = read_file(*options.key_file);
        if (!raw) return std::unexpected{std::move(raw.error())};
        std::string text{raw->begin(), raw->end()};
        if (text.ends_with('\n')) text.pop_back();
        if (text.ends_with('\r')) text.pop_back();
        if (text.empty()) return fail(Errc::Key, "key file is empty");
        options.passphrase = std::move(text);
        return {};
    }
    if (const char* env = std::getenv("STEGOLYX_PASSPHRASE"); env != nullptr && *env != '\0') options.passphrase = env;
    return {};
}

[[nodiscard]] bool is_legacy(std::string_view method) noexcept { return method.starts_with("legacy-"); }

[[nodiscard]] std::string_view saved_label(EntryType type) noexcept {
    switch (type) {
        case EntryType::Text: return "Text";
        case EntryType::Image: return "Image";
        case EntryType::Binary: return "File";
    }
    return "File";
}

[[nodiscard]] constexpr EntryType entry_type_for(SourceKind kind) noexcept {
    switch (kind) {
        case SourceKind::Text:
        case SourceKind::TextFile: return EntryType::Text;
        case SourceKind::ImageFile: return EntryType::Image;
        case SourceKind::BinaryFile: return EntryType::Binary;
    }
    return EntryType::Binary;
}

[[nodiscard]] Result<Container> build_container(const Options& options) {
    Container container;
    for (const Source& source : options.sources) {
        Entry entry;
        switch (source.kind) {
            case SourceKind::Text:
                if (source.value.empty()) return fail(Errc::Argument, "empty text entry");
                entry.type = EntryType::Text;
                entry.data.assign(source.value.begin(), source.value.end());
                break;
            case SourceKind::TextFile:
            case SourceKind::BinaryFile:
            case SourceKind::ImageFile: {
                auto data = read_file(source.value);
                if (!data) return std::unexpected{std::move(data.error())};
                if (source.kind == SourceKind::ImageFile) {
                    const cv::Mat probe = data->empty() ? cv::Mat{} : cv::imdecode(*data, cv::IMREAD_UNCHANGED);
                    if (probe.empty()) return failf(Errc::Image, "'{}' is not a decodable image; use -f to embed it as a binary file", source.value);
                }
                entry.type = entry_type_for(source.kind);
                entry.name = fs::path{source.value}.filename().string();
                entry.data = std::move(*data);
                break;
            }
        }
        container.entries.push_back(std::move(entry));
    }
    if (container.entries.empty()) return fail(Errc::Argument, "no entries given; use -t, -tf, -fg or -f");

    const auto has = [&](SourceKind a, SourceKind b) {
        return std::ranges::any_of(options.sources, [&](const Source& s) { return s.kind == a || s.kind == b; });
    };
    if (options.mode == "text" && !has(SourceKind::Text, SourceKind::TextFile)) return fail(Errc::Argument, "mode text needs -t or -tf");
    if (options.mode == "image" && !has(SourceKind::ImageFile, SourceKind::ImageFile)) return fail(Errc::Argument, "mode image needs -fg");
    if (options.mode == "binary" && !has(SourceKind::BinaryFile, SourceKind::BinaryFile)) return fail(Errc::Argument, "mode binary needs -f");
    return container;
}

[[nodiscard]] Result<void> write_entries(const Container& container, const Options& options, std::ostream& out) {
    const bool directory_mode = container.entries.size() > 1 || (!options.output.empty() && fs::is_directory(options.output));

    if (options.output.empty()) {
        if (container.entries.size() != 1 || container.entries.front().type != EntryType::Text) {
            return fail(Errc::Argument, "Output file not specified. Use -o <output_file> (or a directory for several entries).");
        }
        const Bytes& data = container.entries.front().data;
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.flush();
        if (!out) return fail(Errc::Io, "cannot write to standard output");
        return {};
    }

    if (!directory_mode) {
        const Entry& entry = container.entries.front();
        if (auto written = write_file(options.output, entry.data, true); !written) return written;
        out << saved_label(entry.type) << " saved to " << options.output.string() << '\n';
        return {};
    }

    std::error_code ec;
    fs::create_directories(options.output, ec);
    if (ec || !fs::is_directory(options.output)) return failf(Errc::Io, "cannot use '{}' as output directory", options.output.string());

    std::set<std::string> used;
    for (std::size_t index = 0; index < container.entries.size(); ++index) {
        const Entry& entry = container.entries[index];
        std::string name = safe_file_name(entry, index);
        if (!used.insert(name).second) {
            const fs::path p{name};
            const std::string stem = p.stem().string();
            const std::string extension = p.extension().string();
            name = std::format("{}_{}{}", stem, index, extension);
            for (std::size_t attempt = 1; !used.insert(name).second; ++attempt) name = std::format("{}_{}_{}{}", stem, index, attempt, extension);
        }
        const fs::path target = options.output / name;
        if (auto written = write_file_no_follow(target, entry.data, options.force); !written) {
            return fail(Errc::Io, written.error().message + (options.force ? "" : " (use -force to overwrite)"));
        }
        out << saved_label(entry.type) << " saved to " << target.string() << '\n';
    }
    return {};
}

[[nodiscard]] Result<std::string> single_text(const Options& options) {
    std::string text;
    std::size_t count = 0;
    for (const Source& source : options.sources) {
        if (source.kind == SourceKind::Text) {
            text = source.value;
        } else if (source.kind == SourceKind::TextFile) {
            auto data = read_file(source.value);
            if (!data) return std::unexpected{std::move(data.error())};
            text.assign(data->begin(), data->end());
        } else {
            return fail(Errc::Unsupported, "legacy text methods accept exactly one -t or -tf entry");
        }
        ++count;
    }
    if (count != 1) return fail(Errc::Unsupported, "legacy text methods accept exactly one -t or -tf entry");
    return text;
}

[[nodiscard]] Result<void> verify_written(const fs::path& path, const Container& expected, const ExtractOptions& extract_options) {
    auto reloaded = load_image(path);
    if (!reloaded) return std::unexpected{std::move(reloaded.error())};
    auto container = extract(*reloaded, extract_options);
    if (!container) return failf(Errc::Verify, "verification failed: {}", container.error().message);
    if (!(*container == expected)) return fail(Errc::Verify, "verification failed: extracted data differs from the embedded data");
    return {};
}

class PartialFile {
public:
    PartialFile(fs::path directory, const fs::path& name) : directory_{std::move(directory)}, file_{directory_ / name} {}
    PartialFile(const PartialFile&) = delete;
    PartialFile& operator=(const PartialFile&) = delete;
    PartialFile(PartialFile&&) = delete;
    PartialFile& operator=(PartialFile&&) = delete;
    ~PartialFile() {
        std::error_code ignored;
        fs::remove(file_, ignored);
        fs::remove(directory_, ignored);
    }

    [[nodiscard]] const fs::path& path() const noexcept { return file_; }

private:
    fs::path directory_;
    fs::path file_;
};

[[nodiscard]] Result<fs::path> make_private_directory(const fs::path& target) {
    std::string pattern = (target.parent_path() / ".slx-partial.XXXXXX").string();
    if (::mkdtemp(pattern.data()) == nullptr) {
        const std::error_code ec{errno, std::generic_category()};
        return failf(Errc::Io, "cannot create a temporary directory for '{}': {}", target.string(), ec.message());
    }
    return fs::path{std::move(pattern)};
}

template <class Check>
[[nodiscard]] Result<void> save_verified(const cv::Mat& image, const fs::path& target, bool verify, Check&& check) {
    struct stat existing{};
    mode_t existing_mode = 0;
    bool preserve_existing_mode = false;
    if (::lstat(target.c_str(), &existing) == 0) {
        if (S_ISREG(existing.st_mode)) {
            existing_mode = existing.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO);
            preserve_existing_mode = true;
        }
    } else if (errno != ENOENT) {
        const std::error_code error{errno, std::generic_category()};
        return failf(Errc::Io, "cannot inspect existing output '{}': {}", target.string(), error.message());
    }

    auto directory = make_private_directory(target);
    if (!directory) return std::unexpected{std::move(directory.error())};
    const PartialFile partial{std::move(*directory), target.filename()};
    if (auto saved = save_image(partial.path(), image); !saved) return saved;
    if (verify) {
        if (auto checked = check(partial.path()); !checked) return checked;
    }
    if (preserve_existing_mode && ::chmod(partial.path().c_str(), existing_mode) != 0) {
        const std::error_code error{errno, std::generic_category()};
        return failf(Errc::Io, "cannot preserve permissions for '{}': {}", target.string(), error.message());
    }
    std::error_code ec;
    fs::rename(partial.path(), target, ec);
    if (ec) return failf(Errc::Io, "cannot move the result to '{}': {}", target.string(), ec.message());
    return {};
}

[[nodiscard]] Result<void> run_embed(const Options& options, std::ostream& out) {
    if (options.output.empty()) return fail(Errc::Argument, "Output file not specified. Use -o <output_file>.");
    if (options.mode != "text" && options.mode != "image" && options.mode != "binary" && options.mode != "multi") {
        return fail(Errc::Argument, "Invalid mode specified! Use 'text', 'image', 'binary' or 'multi'.");
    }

    auto cover = load_image(options.input);
    if (!cover) return std::unexpected{std::move(cover.error())};
    cv::Mat img = std::move(*cover);
    cv::Mat original;
    if (options.verbose) original = img.clone();

    if (is_legacy(options.method)) {
        if (!options.passphrase.empty()) return fail(Errc::Unsupported, "legacy methods do not support passphrases");
        if (options.planes != 1) return fail(Errc::Unsupported, "legacy methods only support -bits 1");

        std::string text;
        if (options.method == "legacy-null" || options.method == "legacy-startend") {
            if (options.mode != "text") return fail(Errc::Argument, "legacy text methods require -mode text");
            auto got = single_text(options);
            if (!got) return std::unexpected{std::move(got.error())};
            text = std::move(*got);
            auto embedded = options.method == "legacy-null" ? legacy::null_term::embedTextLSB(img, text) : legacy::start_end::embedTextLSB(img, text);
            if (!embedded) return embedded;
        } else if (options.method == "legacy-image") {
            if (options.mode != "image" || options.sources.size() != 1 || options.sources.front().kind != SourceKind::ImageFile) {
                return fail(Errc::Argument, "legacy-image requires -mode image and exactly one -fg");
            }
            auto fg = load_image(options.sources.front().value);
            if (!fg) return std::unexpected{std::move(fg.error())};
            auto embedded = legacy::image_lsb::embedImageLSB(img, *fg);
            if (!embedded) return embedded;
        } else {
            return failf(Errc::Argument, "Unknown method '{}'", options.method);
        }

        const bool verify_legacy = options.verify && options.method != "legacy-image";
        const auto check_legacy = [&](const fs::path& written) -> Result<void> {
            auto reloaded = load_image(written);
            if (!reloaded) return std::unexpected{std::move(reloaded.error())};
            auto decoded = options.method == "legacy-null" ? legacy::null_term::extractTextLSB(*reloaded) : legacy::start_end::extractTextLSB(*reloaded);
            if (!decoded) return failf(Errc::Verify, "verification failed: {}", decoded.error().message);
            if (*decoded != text) return fail(Errc::Verify, "verification failed: extracted text differs from the embedded text");
            return {};
        };
        if (auto saved = save_verified(img, options.output, verify_legacy, check_legacy); !saved) return saved;
        out << std::format("Embedded into {} using {}\n", options.output.string(), options.method);
        return {};
    }

    const auto algorithm = parse_algorithm(options.method);
    if (!algorithm) return failf(Errc::Argument, "Unknown method '{}'", options.method);

    auto container = build_container(options);
    if (!container) return std::unexpected{std::move(container.error())};

    EmbedOptions embed_options;
    embed_options.algorithm = *algorithm;
    embed_options.planes = options.planes;
    embed_options.passphrase = options.passphrase;
    embed_options.kdf = options.kdf;

    auto report = embed(img, *container, embed_options);
    if (!report) return std::unexpected{std::move(report.error())};
    ExtractOptions extract_options;
    extract_options.passphrase = options.passphrase;
    const auto check_written = [&](const fs::path& written) { return verify_written(written, *container, extract_options); };
    if (auto saved = save_verified(img, options.output, options.verify, check_written); !saved) return saved;

    out << std::format("Embedded {} entr{} ({} bytes) into {} using {} (planes={}, {})\n", container->entries.size(),
                       container->entries.size() == 1 ? "y" : "ies", report->container_bytes, options.output.string(), to_string(report->algorithm),
                       report->planes, report->keyed ? "encrypted" : "unencrypted");
    if (options.verbose) {
        out << std::format("  stream bytes: {} of {} available\n", report->stream_bytes, report->capacity_stream_bytes);
        out << std::format("  samples used: {} of {}\n", report->samples_used, report->samples_total);
        if (report->algorithm == Algorithm::AdaptiveLsb) out << std::format("  adaptive threshold: {}\n", report->threshold);
        if (auto stats = compare_images(original, img); stats) {
            out << std::format("  changed samples: {} ({:.3f}%), PSNR {:.2f} dB, max delta {}\n", stats->changed, stats->changed_ratio * 100.0,
                               stats->psnr, stats->max_abs_diff);
        }
    }
    return {};
}

[[nodiscard]] bool passphrase_is_ignored(const cv::Mat& stego, const Options& options) {
    if (options.passphrase.empty()) return false;
    if (is_legacy(options.method)) return true;
    const auto header = read_header(stego);
    return header && !header->keyed();
}

[[nodiscard]] Result<void> run_extract(const Options& options, std::ostream& out, std::ostream& err) {
    auto stego = load_image(options.input);
    if (!stego) return std::unexpected{std::move(stego.error())};
    if (passphrase_is_ignored(*stego, options)) err << "Warning: passphrase ignored; this payload is neither encrypted nor authenticated\n";

    if (options.method == "legacy-image") {
        if (options.output.empty()) return fail(Errc::Argument, "Output file not specified. Use -o <output_file>.");
        auto hidden = legacy::image_lsb::extractImageLSB(*stego);
        if (!hidden) return std::unexpected{std::move(hidden.error())};
        if (auto saved = save_image(options.output, *hidden); !saved) return saved;
        out << "Image saved to " << options.output.string() << '\n';
        return {};
    }

    if (options.method == "legacy-null" || options.method == "legacy-startend") {
        auto text = options.method == "legacy-null" ? legacy::null_term::extractTextLSB(*stego) : legacy::start_end::extractTextLSB(*stego);
        if (!text) return std::unexpected{std::move(text.error())};
        if (text->empty()) return fail(Errc::Format, "No text extracted");
        Container container;
        container.entries.push_back(Entry{.type = EntryType::Text, .name = {}, .data = Bytes{text->begin(), text->end()}});
        return write_entries(container, options, out);
    }

    if (is_legacy(options.method)) return failf(Errc::Argument, "Unknown method '{}'", options.method);

    ExtractOptions extract_options;
    extract_options.passphrase = options.passphrase;
    auto container = extract(*stego, extract_options);
    if (!container) {
        std::string message = container.error().message;
        if (container.error().code == Errc::Format && message == "no stegolyx header found") {
            message += " (images from older builds need -method legacy-startend or -method legacy-null)";
        }
        return fail(container.error().code, std::move(message));
    }
    return write_entries(*container, options, out);
}

[[nodiscard]] Result<void> run_info(const Options& options, std::ostream& out) {
    auto image = load_image(options.input);
    if (!image) return std::unexpected{std::move(image.error())};
    auto carrier = wrap_carrier(*image);
    if (!carrier) return std::unexpected{std::move(carrier.error())};

    out << std::format("Image: {}\n", options.input.string());
    out << std::format("Size: {}x{}, {} channel(s), {}-bit, {} samples\n", carrier->cols(), carrier->rows(), carrier->channels(), carrier->depth_bits(),
                       carrier->samples());
    if (auto header = read_header(*image); header) {
        out << std::format("Header: algorithm={} planes={} keyed={} stream_bytes={} threshold={} kdf={}\n", to_string(header->algorithm), header->planes,
                           header->keyed() ? "yes" : "no", header->stream_bytes, header->param, to_string(header->kdf));
    } else {
        out << std::format("Header: none ({})\n", header.error().message);
    }
    out << "Capacity in stream bytes (container overhead is 2 bytes + 16 bytes and the name per entry; keyed adds 40):\n";
    for (unsigned planes = 1; planes <= max_planes; ++planes) {
        const std::size_t stream = max_stream_bytes(carrier->samples(), planes);
        out << std::format("  planes {}: {} (single unnamed entry: {} plain, {} keyed)\n", planes, stream,
                           stream > 18 ? stream - 18 : 0, stream > 18 + crypto::seal_overhead ? stream - 18 - crypto::seal_overhead : 0);
    }
    return {};
}

[[nodiscard]] Result<void> run_analyze(const Options& options, std::ostream& out) {
    auto image = load_image(options.input);
    if (!image) return std::unexpected{std::move(image.error())};

    if (!options.reference.empty()) {
        auto cover = load_image(options.reference);
        if (!cover) return std::unexpected{std::move(cover.error())};
        auto stats = compare_images(*cover, *image);
        if (!stats) return std::unexpected{std::move(stats.error())};
        out << std::format("Changed samples: {} of {} ({:.3f}%)\n", stats->changed, stats->samples, stats->changed_ratio * 100.0);
        out << std::format("MSE: {:.6f}  PSNR: {:.2f} dB  max delta: {}\n", stats->mse, stats->psnr, stats->max_abs_diff);
    }

    auto scan = chi_square_scan(*image, 10);
    if (!scan) return std::unexpected{std::move(scan.error())};
    out << "Chi-square pairs-of-values scan (p close to 1 suggests equalised LSB pairs, i.e. LSB replacement in that prefix):\n";
    for (const ChiSquarePoint& point : *scan) {
        out << std::format("  first {:>5.1f}% ({} samples): chi2={:.2f} dof={} p={:.4f}\n", point.prefix_fraction * 100.0, point.samples,
                           point.statistic, point.degrees_of_freedom, point.p_embedded);
    }
    return {};
}

}

int run(std::span<const std::string_view> args, std::ostream& out, std::ostream& err) {
    const auto finish = [&](int status) {
        out.flush();
        if (status == 0 && !out) err << "Error: cannot write to standard output\n";
        err.flush();
        return out.good() && err.good() ? status : 1;
    };

    try {
        auto parsed = parse_arguments(args);
        if (!parsed) {
            err << "Error: " << parsed.error().message << '\n';
            return finish(1);
        }
        Options options = std::move(*parsed);
        if (options.help || args.empty()) {
            out << usage_text;
            return finish(options.help ? 0 : 1);
        }
        if (options.input.empty()) {
            err << "Error: Input file not specified. Use -i <input_file>.\n";
            return finish(1);
        }
        if (auto key = resolve_passphrase(options); !key) {
            err << "Error: " << key.error().message << '\n';
            return finish(1);
        }

        Result<void> result;
        if (options.mode == "info") result = run_info(options, out);
        else if (options.mode == "analyze") result = run_analyze(options, out);
        else if (options.extract) result = run_extract(options, out, err);
        else result = run_embed(options, out);

        if (!result) {
            err << "Error: " << result.error().message << '\n';
            return finish(1);
        }
        return finish(0);
    } catch (const std::exception& e) {
        err << "Error: " << e.what() << '\n';
        return finish(1);
    }
}

}
