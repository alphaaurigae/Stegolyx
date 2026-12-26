#include <array>
#include <cerrno>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <opencv2/imgcodecs.hpp>

#include "TestSupport.h"
#include "core/Adaptive.h"
#include "core/Analysis.h"
#include "core/Container.h"
#include "core/Embedder.h"
#include "core/ImageIo.h"

using slxtest::Runner;

namespace {

namespace fs = std::filesystem;

struct CarrierSpec {
    const char* name;
    int channels;
    int depth;
};

constexpr std::array<CarrierSpec, 5> carriers{{
    {"gray8", 1, CV_8U},
    {"rgb8", 3, CV_8U},
    {"rgba8", 4, CV_8U},
    {"rgb16", 3, CV_16U},
    {"gray16", 1, CV_16U},
}};

slx::Container sample_container(std::size_t binary_bytes, std::uint32_t seed) {
    slx::Container container;
    container.entries.push_back({slx::EntryType::Text, "", {'h', 'e', 'l', 'l', 'o', '\n', 'w', 'o', 'r', 'l', 'd'}});
    container.entries.push_back({slx::EntryType::Binary, "blob.bin", slxtest::random_bytes(binary_bytes, seed)});
    return container;
}

bool only_low_planes_changed(const cv::Mat& before, const cv::Mat& after, unsigned planes) {
    if (before.size() != after.size() || before.type() != after.type()) return false;
    const std::uint32_t mask = (1U << planes) - 1U;
    const std::size_t bytes = before.total() * before.elemSize();
    const std::size_t step = before.depth() == CV_16U ? 2 : 1;
    for (std::size_t i = 0; i < bytes; i += step) {
        const std::uint8_t a = before.data[i];
        const std::uint8_t b = after.data[i];
        if ((a & ~mask) != (b & ~mask)) return false;
        if (step == 2 && before.data[i + 1] != after.data[i + 1]) return false;
    }
    return true;
}

void test_matrix(Runner& t) {
    const std::array<slx::Algorithm, 3> algorithms{slx::Algorithm::Lsb, slx::Algorithm::RandomLsb, slx::Algorithm::AdaptiveLsb};
    for (const CarrierSpec& spec : carriers) {
        const cv::Mat cover = slxtest::make_image(48, 64, spec.channels, spec.depth, 21);
        for (const slx::Algorithm algorithm : algorithms) {
            for (const unsigned planes : {1U, 2U, 3U, 4U}) {
                const bool keyed_case = algorithm == slx::Algorithm::RandomLsb || (spec.channels == 3 && spec.depth == CV_8U && planes != 3);
                for (const bool keyed : {false, true}) {
                    if (keyed && !keyed_case) continue;
                    if (!keyed && algorithm == slx::Algorithm::RandomLsb) continue;
                    if (keyed && algorithm == slx::Algorithm::RandomLsb && planes != 1 && planes != 4) continue;

                    cv::Mat work = cover.clone();
                    const slx::Container container = sample_container(150, 100 + planes);
                    slx::EmbedOptions options;
                    options.algorithm = algorithm;
                    options.planes = planes;
                    if (keyed) options.passphrase = "p\xC3\xA4ss word";
                    const std::string label = std::format("{} {} planes={} keyed={}", spec.name, slx::to_string(algorithm), planes, keyed);

                    const auto report = slx::embed(work, container, options);
                    t.expect(report.has_value(), label + " embed");
                    if (!report) {
                        std::cerr << "    " << report.error().message << '\n';
                        continue;
                    }
                    t.expect(only_low_planes_changed(cover, work, planes), label + " only low planes changed");

                    slx::ExtractOptions extract_options;
                    if (keyed) extract_options.passphrase = options.passphrase;
                    const auto extracted = slx::extract(work, extract_options);
                    t.expect(extracted.has_value() && *extracted == container, label + " extract equals input");
                }
            }
        }
    }
}


void test_unicode_text_roundtrip(Runner& t) {
    const std::string text =
        "English: The quick brown fox.\n"
        "German: ä ö ü Ä Ö Ü ß ẞ\n"
        "French: à â æ ç é è ê ë î ï ô œ ù û ü ÿ À Â Æ Ç É È Ê Ë Î Ï Ô Œ Ù Û Ü Ÿ\n"
        "European: á í ó ú ñ ý č ć š ž ř ů ű ő ł ą ę đ ð þ\n"
        "Typography: € £ ¥ ¢ ¤ © ® ™ ℠ ° § ¶ ± × ÷ µ ⁰¹²³⁴⁵⁶⁷⁸⁹ ₀₁₂₃₄₅₆₇₈₉ ¼ ½ ¾ † ‡ ‰ ‱ « » ‹ › „ “ ” ‘ ’ ‚ ‐ ‑ ‒ – — ― … · • ‣ ´ ¨ ¸ ˆ ˇ ˘ ˚ ˜ ¯ ˙ ˝ ˛ ª º ¡ ¿ № ℃ ℉ ℗ ⁄ ⁺ ⁻ ⁼ ⁽ ⁾ ₊ ₋ ₌ ₍ ₎\n"
        "Whitespace:\tTab\rCarriage return\nLine feed";

    slx::Bytes text_bytes;
    text_bytes.reserve(text.size());
    for (const char value : text) {
        text_bytes.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(value)));
    }

    slx::Container container;
    container.entries.push_back({slx::EntryType::Text, "unicode.txt", std::move(text_bytes)});

    const cv::Mat cover = slxtest::make_image(160, 160, 3, CV_8U, 29);
    for (const slx::Algorithm algorithm : {slx::Algorithm::Lsb, slx::Algorithm::AdaptiveLsb, slx::Algorithm::RandomLsb}) {
        slx::EmbedOptions embed_options;
        embed_options.algorithm = algorithm;
        embed_options.planes = 2;
        if (algorithm == slx::Algorithm::RandomLsb) embed_options.passphrase = "unicode-roundtrip";

        cv::Mat stego = cover.clone();
        const auto embedded = slx::embed(stego, container, embed_options);
        t.expect(embedded.has_value(), std::format("{} embeds Unicode text", slx::to_string(algorithm)));
        if (!embedded) continue;

        slx::ExtractOptions extract_options;
        extract_options.passphrase = embed_options.passphrase;
        const auto extracted = slx::extract(stego, extract_options);
        t.expect(extracted.has_value() && *extracted == container,
                 std::format("{} preserves UTF-8 bytes and whitespace", slx::to_string(algorithm)));
    }
}

void test_capacity_boundaries(Runner& t) {
    cv::Mat cover = slxtest::make_image(30, 30, 3, CV_8U, 4);
    const std::size_t samples = static_cast<std::size_t>(cover.total()) * 3U;
    for (const unsigned planes : {1U, 2U, 4U}) {
        const std::size_t capacity = slx::max_stream_bytes(samples, planes);
        const std::size_t overhead = slx::container_prefix_bytes + slx::entry_fixed_bytes;

        slx::Container exact;
        exact.entries.push_back({slx::EntryType::Binary, "", slxtest::random_bytes(capacity - overhead, 7)});
        cv::Mat work = cover.clone();
        slx::EmbedOptions options;
        options.planes = planes;
        const auto fits = slx::embed(work, exact, options);
        t.expect(fits.has_value(), std::format("exact fit planes={}", planes));
        const auto back = slx::extract(work, {});
        t.expect(back.has_value() && *back == exact, std::format("exact fit extracts planes={}", planes));

        slx::Container too_big;
        too_big.entries.push_back({slx::EntryType::Binary, "", slxtest::random_bytes(capacity - overhead + 1, 7)});
        cv::Mat refused = cover.clone();
        const auto result = slx::embed(refused, too_big, options);
        t.expect(!result && result.error().code == slx::Errc::Capacity, std::format("one byte too many is refused planes={}", planes));
        t.expect(slxtest::identical(refused, cover), "failed embed leaves the image untouched");
    }

    slx::Container tiny;
    tiny.entries.push_back({slx::EntryType::Text, "", {'x'}});
    cv::Mat small = slxtest::make_image(4, 4, 3, CV_8U, 1);
    const auto result = slx::embed(small, tiny, {});
    t.expect(!result && result.error().code == slx::Errc::Capacity, "carrier smaller than header is refused");
}

void test_keys_and_corruption(Runner& t) {
    const cv::Mat cover = slxtest::make_image(60, 60, 3, CV_8U, 8);
    const slx::Container container = sample_container(300, 12);

    slx::EmbedOptions keyed;
    keyed.passphrase = "secret";
    cv::Mat keyed_image = cover.clone();
    t.expect(slx::embed(keyed_image, container, keyed).has_value(), "keyed embed");

    const auto no_key = slx::extract(keyed_image, {});
    t.expect(!no_key && no_key.error().code == slx::Errc::Key, "missing passphrase reports Key");
    slx::ExtractOptions wrong;
    wrong.passphrase = "Secret";
    const auto bad_key = slx::extract(keyed_image, wrong);
    t.expect(!bad_key && bad_key.error().code == slx::Errc::Crypto, "wrong passphrase reports Crypto");

    slx::EmbedOptions random_mode;
    random_mode.algorithm = slx::Algorithm::RandomLsb;
    cv::Mat refused = cover.clone();
    const auto no_pass = slx::embed(refused, container, random_mode);
    t.expect(!no_pass && no_pass.error().code == slx::Errc::Key, "random-lsb without passphrase refused");

    cv::Mat plain_image = cover.clone();
    t.expect(slx::embed(plain_image, container, {}).has_value(), "plain embed");
    slx::ExtractOptions ignored;
    ignored.passphrase = "unused";
    const auto ignored_result = slx::extract(plain_image, ignored);
    t.expect(ignored_result.has_value() && *ignored_result == container, "passphrase ignored for unkeyed image");

    cv::Mat header_damage = plain_image.clone();
    header_damage.data[100] = static_cast<std::uint8_t>(header_damage.data[100] ^ 1U);
    const auto header_result = slx::extract(header_damage, {});
    t.expect(!header_result && header_result.error().code == slx::Errc::Checksum, "damaged header reports Checksum");

    cv::Mat payload_damage = plain_image.clone();
    const std::size_t victim = slx::header_samples + 200;
    payload_damage.data[victim] = static_cast<std::uint8_t>(payload_damage.data[victim] ^ 1U);
    const auto payload_result = slx::extract(payload_damage, {});
    t.expect(!payload_result && payload_result.error().code == slx::Errc::Checksum, "damaged payload reports Checksum");

    cv::Mat keyed_damage = keyed_image.clone();
    keyed_damage.data[victim] = static_cast<std::uint8_t>(keyed_damage.data[victim] ^ 1U);
    slx::ExtractOptions right;
    right.passphrase = "secret";
    const auto keyed_result = slx::extract(keyed_damage, right);
    t.expect(!keyed_result && keyed_result.error().code == slx::Errc::Crypto, "damaged keyed payload fails authentication");

    const cv::Mat untouched = slxtest::make_image(60, 60, 3, CV_8U, 99);
    const auto none = slx::extract(untouched, {});
    t.expect(!none && none.error().code == slx::Errc::Format, "plain image reports Format (no header)");
}

void test_determinism(Runner& t) {
    const cv::Mat cover = slxtest::make_image(50, 50, 3, CV_8U, 31);
    const slx::Container container = sample_container(100, 1);
    cv::Mat a = cover.clone();
    cv::Mat b = cover.clone();
    t.expect(slx::embed(a, container, {}).has_value() && slx::embed(b, container, {}).has_value(), "embed twice");
    t.expect(slxtest::identical(a, b), "unkeyed embedding is deterministic");

    slx::EmbedOptions keyed;
    keyed.passphrase = "k";
    cv::Mat c = cover.clone();
    cv::Mat d = cover.clone();
    t.expect(slx::embed(c, container, keyed).has_value() && slx::embed(d, container, keyed).has_value(), "keyed embed twice");
    t.expect(!slxtest::identical(c, d), "keyed embedding uses fresh salt and nonce");
}

void test_random_spreads_adaptive_targets(Runner& t) {
    const cv::Mat cover = slxtest::make_image(100, 100, 3, CV_8U, 5);
    const std::size_t samples = 30000;
    const slx::Container container = sample_container(slx::max_stream_bytes(samples, 1) / 4, 3);

    const auto last_quarter_changes = [&](const cv::Mat& image) {
        std::size_t changed = 0;
        const std::size_t begin = samples / 4 * 3;
        for (std::size_t i = begin; i < samples; ++i) {
            if (image.data[i] != cover.data[i]) ++changed;
        }
        return changed;
    };

    slx::EmbedOptions sequential;
    cv::Mat seq = cover.clone();
    t.expect(slx::embed(seq, container, sequential).has_value(), "sequential embed");
    t.expect(last_quarter_changes(seq) == 0, "sequential payload stays in the prefix");

    slx::EmbedOptions random_mode;
    random_mode.algorithm = slx::Algorithm::RandomLsb;
    random_mode.passphrase = "spread";
    cv::Mat rnd = cover.clone();
    t.expect(slx::embed(rnd, container, random_mode).has_value(), "random embed");
    t.expect(last_quarter_changes(rnd) > 500, "random payload is spread across the image");

    slx::EmbedOptions adaptive;
    adaptive.algorithm = slx::Algorithm::AdaptiveLsb;
    cv::Mat ada = cover.clone();
    const auto report = slx::embed(ada, container, adaptive);
    t.expect(report.has_value() && report->threshold > 0, "adaptive picks a non-trivial threshold");
    if (report) {
        const auto carrier = slx::wrap_carrier(std::as_const(cover));
        if (carrier) {
            const auto complexity = slx::complexity_map(*carrier, 1);
            std::size_t violations = 0;
            auto cover_carrier = slx::wrap_carrier(std::as_const(cover), slx::ChannelOrder::Canonical);
            auto ada_carrier = slx::wrap_carrier(std::as_const(ada), slx::ChannelOrder::Canonical);
            for (std::size_t s = slx::header_samples; s < carrier->samples(); ++s) {
                if (complexity[s] < report->threshold && cover_carrier->value(s) != ada_carrier->value(s)) ++violations;
            }
            t.expect(violations == 0, "adaptive never touches samples below the threshold");
        }
    }
}

void test_nested(Runner& t) {
    const cv::Mat inner_cover = slxtest::make_image(40, 40, 3, CV_8U, 77);
    cv::Mat inner = inner_cover.clone();
    slx::Container secret;
    secret.entries.push_back({slx::EntryType::Text, "", {'d', 'e', 'e', 'p'}});
    t.expect(slx::embed(inner, secret, {}).has_value(), "inner embed");
    std::vector<std::uint8_t> inner_png;
    t.expect(cv::imencode(".png", inner, inner_png), "inner encode");

    cv::Mat outer = slxtest::make_image(160, 160, 3, CV_8U, 78);
    slx::Container wrapper;
    wrapper.entries.push_back({slx::EntryType::Image, "inner.png", inner_png});
    t.expect(slx::embed(outer, wrapper, {}).has_value(), "outer embed");

    const auto first = slx::extract(outer, {});
    t.expect(first.has_value() && first->entries.size() == 1 && first->entries[0].data == inner_png, "outer yields the inner file byte for byte");
    if (first && !first->entries.empty()) {
        const cv::Mat decoded = cv::imdecode(first->entries[0].data, cv::IMREAD_UNCHANGED);
        const auto second = slx::extract(decoded, {});
        t.expect(second.has_value() && *second == secret, "inner payload survives nesting");
    }
}

void test_files_on_disk(Runner& t) {
    const fs::path dir = fs::temp_directory_path() / "stegolyx_test_files";
    fs::create_directories(dir);
    struct Case {
        const char* name;
        const char* file;
        int channels;
        int depth;
    };
    const std::array<Case, 22> disk_cases{{
        {"gray8 png", "g8.png", 1, CV_8U},
        {"rgb8 png", "c8.png", 3, CV_8U},
        {"rgba8 png", "a8.png", 4, CV_8U},
        {"gray16 png", "g16.png", 1, CV_16U},
        {"rgb16 png", "c16.png", 3, CV_16U},
        {"rgba16 png", "a16.png", 4, CV_16U},
        {"gray8 bmp", "g8.bmp", 1, CV_8U},
        {"rgb8 bmp", "c8.bmp", 3, CV_8U},
        {"gray8 tiff", "g8.tiff", 1, CV_8U},
        {"rgb8 tiff", "c8.tiff", 3, CV_8U},
        {"rgba8 tiff", "a8.tiff", 4, CV_8U},
        {"rgb16 tiff", "c16.tiff", 3, CV_16U},
        {"rgba16 tiff", "a16.tiff", 4, CV_16U},
        {"gray16 tif", "g16.tif", 1, CV_16U},
        {"rgb8 ppm", "c8.ppm", 3, CV_8U},
        {"rgb16 ppm", "c16.ppm", 3, CV_16U},
        {"gray8 pgm", "g8.pgm", 1, CV_8U},
        {"gray16 pgm", "g16.pgm", 1, CV_16U},
        {"gray8 pnm", "g8.pnm", 1, CV_8U},
        {"rgb8 pnm", "c8.pnm", 3, CV_8U},
        {"gray16 pnm", "g16.pnm", 1, CV_16U},
        {"rgb16 pnm", "c16.pnm", 3, CV_16U},
    }};
    for (const Case& c : disk_cases) {
        const cv::Mat cover = slxtest::make_image(50, 70, c.channels, c.depth, 41);
        cv::Mat work = cover.clone();
        const slx::Container container = sample_container(200, 6);
        slx::EmbedOptions options;
        options.planes = 2;
        t.expect(slx::embed(work, container, options).has_value(), std::string{c.name} + " embed");
        const fs::path path = dir / c.file;
        const auto saved = slx::save_image(path, work);
        t.expect(saved.has_value(), std::string{c.name} + " save");
        const auto loaded = slx::load_image(path);
        t.expect(loaded.has_value() && slxtest::identical(*loaded, work), std::string{c.name} + " pixels survive the file");
        if (loaded) {
            const auto extracted = slx::extract(*loaded, {});
            t.expect(extracted.has_value() && *extracted == container, std::string{c.name} + " extract from disk");
        }
    }

    const cv::Mat lossy = slxtest::make_image(20, 20, 3, CV_8U, 1);
    for (const char* name : {"x.jpg", "x.jpeg", "x.webp", "x", "x.JPG"}) {
        const auto rejected = slx::save_image(dir / name, lossy);
        t.expect(!rejected && rejected.error().code == slx::Errc::Unsupported, std::string{"lossy or unknown output rejected: "} + name);
        t.expect(!fs::exists(dir / name), std::string{"nothing written for "} + name);
    }
    struct Refused {
        const char* file;
        int channels;
        int depth;
    };
    for (const Refused& r : std::array<Refused, 6>{{
             {"deep.bmp", 3, CV_16U},
             {"alpha.bmp", 4, CV_8U},
             {"noise.pbm", 1, CV_8U},
             {"alpha.ppm", 4, CV_8U},
             {"color.pgm", 3, CV_8U},
             {"alpha.pnm", 4, CV_16U},
         }}) {
        const auto rejected = slx::save_image(dir / r.file, slxtest::make_image(20, 20, r.channels, r.depth, 1));
        t.expect(!rejected && rejected.error().code == slx::Errc::Unsupported, std::string{"unrepresentable output rejected: "} + r.file);
        t.expect(!fs::exists(dir / r.file), std::string{"nothing written for "} + r.file);
    }
    cv::Mat binary(20, 20, CV_8UC1);
    for (int y = 0; y < binary.rows; ++y) {
        for (int x = 0; x < binary.cols; ++x) binary.at<std::uint8_t>(y, x) = (x + y) % 2 == 0 ? 0 : 255;
    }
    const auto binary_saved = slx::save_image(dir / "binary.pbm", binary);
    const auto binary_loaded = slx::load_image(dir / "binary.pbm");
    t.expect(binary_saved.has_value(), "exact binary pbm accepted");
    t.expect(binary_loaded.has_value() && slxtest::identical(*binary_loaded, binary), "binary pbm pixels survive the file");
    const auto upper = slx::save_image(dir / "UPPER.PNG", lossy);
    t.expect(upper.has_value() && fs::exists(dir / "UPPER.PNG"), "uppercase extension accepted and file name preserved");

    t.expect(!slx::load_image(dir / "does_not_exist.png").has_value(), "missing file reported");
    fs::remove_all(dir);
}

void test_file_helpers(Runner& t) {
    const fs::path dir = fs::temp_directory_path() / "stegolyx_test_helpers";
    fs::create_directories(dir);
    const slx::Bytes data = slxtest::random_bytes(500, 2);
    t.expect(slx::write_file(dir / "a.bin", data, false).has_value(), "write new file");
    t.expect(!slx::write_file(dir / "a.bin", data, false).has_value(), "refuse to overwrite without permission");
    t.expect(slx::write_file(dir / "a.bin", data, true).has_value(), "overwrite when allowed");
    const auto back = slx::read_file(dir / "a.bin");
    t.expect(back.has_value() && *back == data, "read back");
    t.expect(slx::write_file(dir / "empty.bin", {}, false).has_value(), "write empty");
    const auto empty = slx::read_file(dir / "empty.bin");
    t.expect(empty.has_value() && empty->empty(), "read empty");
    const fs::path input_pipe = dir / "input.pipe";
    std::error_code remove_error;
    fs::remove(input_pipe, remove_error);
    const bool pipe_created = ::mkfifo(input_pipe.c_str(), 0600) == 0;
    t.expect(pipe_created, "create input pipe");
    if (pipe_created) {
        bool pipe_written = false;
        std::jthread writer([&] {
            const int descriptor = ::open(input_pipe.c_str(), O_WRONLY | O_CLOEXEC);
            if (descriptor < 0) return;
            std::size_t offset = 0;
            while (offset < data.size()) {
                const ssize_t written = ::write(descriptor, data.data() + offset, data.size() - offset);
                if (written < 0 && errno == EINTR) continue;
                if (written <= 0) break;
                offset += static_cast<std::size_t>(written);
            }
            pipe_written = offset == data.size();
            if (::close(descriptor) != 0) pipe_written = false;
        });
        const auto piped = slx::read_file(input_pipe);
        writer.join();
        t.expect(piped.has_value() && *piped == data, "read input pipe without a seekable file size");
        t.expect(pipe_written, "input pipe writer completed");
    }
    t.expect(slx::write_file_no_follow(dir / "n.bin", data, false).has_value(), "no-follow write of a new file");
    struct stat private_file{};
    t.expect(::stat((dir / "n.bin").c_str(), &private_file) == 0 && (private_file.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO)) == 0600,
             "new extracted file has private permissions");
    t.expect(!slx::write_file_no_follow(dir / "n.bin", data, false).has_value(), "no-follow write refuses to overwrite");
    fs::permissions(dir / "n.bin", fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read, fs::perm_options::replace);
    t.expect(slx::write_file_no_follow(dir / "n.bin", data, true).has_value(), "no-follow overwrite when allowed");
    struct stat preserved_file{};
    t.expect(::stat((dir / "n.bin").c_str(), &preserved_file) == 0 && (preserved_file.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO)) == 0640,
             "overwrite preserves existing file permissions");
    fs::create_symlink("a.bin", dir / "link.bin");
    t.expect(!slx::write_file_no_follow(dir / "link.bin", {}, true).has_value(), "no-follow write refuses a symlink");
    const auto linked = slx::read_file(dir / "a.bin");
    t.expect(linked.has_value() && *linked == data, "symlink target unchanged");
    t.expect(slx::write_file(dir / "victim.bin", data, false).has_value(), "write hard-link victim");
    fs::create_hard_link(dir / "victim.bin", dir / "hardlink.bin");
    const slx::Bytes replacement = slxtest::random_bytes(300, 9);
    t.expect(slx::write_file_no_follow(dir / "hardlink.bin", replacement, true).has_value(), "atomic overwrite of hard link succeeds");
    const auto victim = slx::read_file(dir / "victim.bin");
    const auto hardlink = slx::read_file(dir / "hardlink.bin");
    t.expect(victim.has_value() && *victim == data, "hard-link target remains unchanged");
    t.expect(hardlink.has_value() && *hardlink == replacement, "overwritten path contains replacement data");
    const fs::path fifo = dir / "fifo.bin";
    t.expect(::mkfifo(fifo.c_str(), 0600) == 0, "create FIFO for extraction test");
    t.expect(!slx::write_file_no_follow(fifo, data, true).has_value(), "no-follow write refuses a FIFO");
    t.expect(fs::is_fifo(fifo), "FIFO remains unchanged");
    fs::remove_all(dir);
}

void test_analysis(Runner& t) {
    const cv::Mat cover = slxtest::make_image(80, 80, 3, CV_8U, 14);
    cv::Mat stego = cover.clone();
    const slx::Container container = sample_container(1500, 4);
    t.expect(slx::embed(stego, container, {}).has_value(), "embed for analysis");
    const auto stats = slx::compare_images(cover, stego);
    t.expect(stats.has_value() && stats->changed > 0 && stats->max_abs_diff == 1 && stats->psnr > 50.0, "diff statistics");
    const auto identical_stats = slx::compare_images(cover, cover);
    t.expect(identical_stats.has_value() && identical_stats->changed == 0 && std::isinf(identical_stats->psnr), "identical images have infinite PSNR");
    t.expect(!slx::compare_images(cover, slxtest::make_image(80, 81, 3, CV_8U, 1)).has_value(), "size mismatch rejected");

    const auto scan = slx::chi_square_scan(stego, 10);
    t.expect(scan.has_value() && scan->size() == 10 && scan->back().prefix_fraction == 1.0, "chi-square scan shape");
}

void test_fuzz_extract(Runner& t) {
    std::mt19937 rng{2024};
    const cv::Mat cover = slxtest::make_image(40, 50, 3, CV_8U, 61);
    const slx::Container container = sample_container(120, 8);
    std::size_t silent_corruptions = 0;
    std::size_t runs = 0;

    for (const slx::Algorithm algorithm : {slx::Algorithm::Lsb, slx::Algorithm::AdaptiveLsb, slx::Algorithm::RandomLsb}) {
        for (const bool keyed : {false, true}) {
            if (algorithm == slx::Algorithm::RandomLsb && !keyed) continue;
            slx::EmbedOptions options;
            options.algorithm = algorithm;
            options.planes = 1 + static_cast<unsigned>(rng() % 3U);
            if (keyed) options.passphrase = "fuzz";
            cv::Mat stego = cover.clone();
            if (!slx::embed(stego, container, options)) {
                t.expect(false, "fuzz setup embed");
                continue;
            }
            slx::ExtractOptions extract_options;
            if (keyed) extract_options.passphrase = "fuzz";

            const int iterations = keyed ? 12 : 400;
            for (int i = 0; i < iterations; ++i) {
                cv::Mat damaged = stego.clone();
                const unsigned flips = 1 + static_cast<unsigned>(rng() % 24U);
                for (unsigned f = 0; f < flips; ++f) {
                    const std::size_t where = rng() % (static_cast<std::size_t>(damaged.total()) * 3U);
                    damaged.data[where] = static_cast<std::uint8_t>(damaged.data[where] ^ (1U << (rng() % 2U)));
                }
                const auto result = slx::extract(damaged, extract_options);
                ++runs;
                if (result.has_value() && !(*result == container)) ++silent_corruptions;
            }
        }
    }
    t.expect(runs > 0 && silent_corruptions == 0, "corrupted images never decode to different content");

    std::size_t accepted_garbage = 0;
    for (int i = 0; i < 300; ++i) {
        constexpr std::array<int, 3> channel_options{1, 3, 4};
        cv::Mat noise(24 + static_cast<int>(rng() % 30U), 24 + static_cast<int>(rng() % 30U), CV_8UC(channel_options[rng() % 3U]));
        cv::randu(noise, cv::Scalar::all(0), cv::Scalar::all(255));
        if (slx::extract(noise, {}).has_value()) ++accepted_garbage;
    }
    t.expect(accepted_garbage == 0, "random noise images are rejected cleanly");

    cv::Mat forged = cover.clone();
    slx::Header header;
    header.stream_bytes = 0xFFFFFFFFFFFFFFFFULL;
    const slx::Bytes raw = slx::encode_header(header);
    auto carrier = slx::wrap_carrier(forged);
    if (carrier) {
        for (std::size_t bit = 0; bit < raw.size() * 8U; ++bit) carrier->set_low(bit, 1, (static_cast<unsigned>(raw[bit / 8U]) >> (7U - bit % 8U)) & 1U);
        const auto result = slx::extract(forged, {});
        t.expect(!result && result.error().code == slx::Errc::Format, "forged oversized stream length is rejected before allocation");
    }
}

constexpr std::array<slxtest::TestCase, 11> cases{{
    {"matrix", test_matrix},
    {"unicode_text_roundtrip", test_unicode_text_roundtrip},
    {"capacity_boundaries", test_capacity_boundaries},
    {"keys_and_corruption", test_keys_and_corruption},
    {"determinism", test_determinism},
    {"random_and_adaptive_placement", test_random_spreads_adaptive_targets},
    {"nested", test_nested},
    {"files_on_disk", test_files_on_disk},
    {"file_helpers", test_file_helpers},
    {"analysis", test_analysis},
    {"fuzz_extract", test_fuzz_extract},
}};

}

int main() { return slxtest::run_all(cases); }
