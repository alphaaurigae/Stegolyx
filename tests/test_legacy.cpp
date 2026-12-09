#include <array>
#include <format>
#include <random>
#include <string>

#include "TestSupport.h"
#include "Image_LSB.h"
#include "Text_LSB_null.h"
#include "Text_LSB_start-end.h"
#include "core/BitIo.h"
#include "core/Carrier.h"

using slxtest::Runner;

namespace {

std::string printable_ascii() {
    std::string text;
    for (int c = 0x20; c <= 0x7E; ++c) text.push_back(static_cast<char>(c));
    return text;
}

void test_null_roundtrip_and_terminator(Runner& t) {
    for (const auto& spec : std::array<std::array<int, 2>, 5>{{{1, CV_8U}, {3, CV_8U}, {4, CV_8U}, {3, CV_16U}, {1, CV_16U}}}) {
        const cv::Mat cover = slxtest::make_image(40, 50, spec[0], spec[1], 2);
        cv::Mat work = cover.clone();
        const std::string text = printable_ascii() + " daremightythings";
        const auto embedded = legacy::null_term::embedTextLSB(work, text);
        t.expect(embedded.has_value(), "null embed");
        const auto decoded = legacy::null_term::extractTextLSB(work);
        t.expect(decoded.has_value() && *decoded == text, std::format("null roundtrip channels={} depth={}", spec[0], spec[1]));

        auto carrier = slx::wrap_carrier(work, slx::ChannelOrder::Native);
        if (carrier) {
            std::uint32_t terminator = 0;
            for (std::size_t bit = 0; bit < 8; ++bit) terminator = (terminator << 1U) | carrier->low(text.size() * 8U + bit, 1);
            t.expect(terminator == 0, "NUL terminator is actually written");
        }
    }
}

void test_null_capacity_and_validation(Runner& t) {
    cv::Mat cover = slxtest::make_image(8, 8, 1, CV_8U, 3);
    const std::size_t samples = 64;
    const std::string fits(samples / 8 - 1, 'a');
    cv::Mat work = cover.clone();
    t.expect(legacy::null_term::embedTextLSB(work, fits).has_value(), "text plus terminator exactly fills the carrier");
    const auto decoded = legacy::null_term::extractTextLSB(work);
    t.expect(decoded.has_value() && *decoded == fits, "exact fit decodes");

    cv::Mat refused = cover.clone();
    const auto too_long = legacy::null_term::embedTextLSB(refused, fits + "a");
    t.expect(!too_long && too_long.error().code == slx::Errc::Capacity, "one byte too many is refused");
    t.expect(slxtest::identical(refused, cover), "refused embed leaves the image untouched");

    for (const auto& bad : {std::string{"line\nbreak"}, std::string{"tab\t"}, std::string{"caf\xC3\xA9"}, std::string{"nul\0x", 5}}) {
        cv::Mat w = cover.clone();
        const auto result = legacy::null_term::embedTextLSB(w, bad);
        t.expect(!result && result.error().code == slx::Errc::Argument, "non-printable text is refused instead of silently truncated");
    }

    cv::Mat floating(8, 8, CV_32FC1, cv::Scalar::all(0));
    t.expect(!legacy::null_term::embedTextLSB(floating, "x").has_value(), "float carrier refused");
}

void test_null_ignores_trailing_noise(Runner& t) {
    cv::Mat cover(10, 40, CV_8UC1);
    auto carrier = slx::wrap_carrier(cover, slx::ChannelOrder::Native);
    if (!carrier) {
        t.expect(false, "wrap");
        return;
    }
    const std::array<std::uint8_t, 5> pattern{'A', 'B', 'C', 'D', 'E'};
    for (std::size_t s = 0; s < carrier->samples(); ++s) cover.data[s] = static_cast<std::uint8_t>(((static_cast<unsigned>(pattern[(s / 8) % 5]) >> (7U - s % 8U)) & 1U) | 0x80U);
    const auto before = legacy::null_term::extractTextLSB(cover);
    t.expect(before.has_value() && before->size() == 50 && before->starts_with("ABCDE"), "carrier whose noise looks like text reads on (old behaviour)");
    cv::Mat work = cover.clone();
    t.expect(legacy::null_term::embedTextLSB(work, "hi").has_value(), "embed into text-like noise");
    const auto after = legacy::null_term::extractTextLSB(work);
    t.expect(after.has_value() && *after == "hi", "terminator stops decoding exactly at the end of the text");
}

void test_obfuscation(Runner& t) {
    t.expect(legacy::obfuscateText("A(") == "\xEF\xBB\xBF\xE0\x02\x09", "golden obfuscation vector");
    const std::string all = printable_ascii();
    t.expect(legacy::deobfuscateText(legacy::obfuscateText(all)) == all, "obfuscation roundtrip over printable ASCII");
    const std::string mixed = "line1\nline2\t\"quoted\" caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80 \r\n";
    t.expect(legacy::deobfuscateText(legacy::obfuscateText(mixed)) == mixed, "unmapped bytes (newlines, UTF-8) pass through");
    t.expect(legacy::deobfuscateText("").empty(), "empty input");
    t.expect(legacy::deobfuscateText("\xE2\x80") == "\xE2\x80", "truncated sequence passes through instead of throwing");
    t.expect(legacy::obfuscationMap.size() == 95, "table has 95 entries");
}

void test_start_end_roundtrip(Runner& t) {
    const std::array<std::string, 5> texts{printable_ascii(), "multi\nline\r\ntext\twith tabs", "umlauts \xC3\xA4\xC3\xB6\xC3\xBC \xE2\x82\xAC", "(", std::string(100, 'z')};
    for (const auto& spec : std::array<std::array<int, 2>, 4>{{{1, CV_8U}, {3, CV_8U}, {4, CV_8U}, {3, CV_16U}}}) {
        const cv::Mat cover = slxtest::make_image(60, 70, spec[0], spec[1], 6);
        for (const std::string& text : texts) {
            cv::Mat work = cover.clone();
            const auto embedded = legacy::start_end::embedTextLSB(work, text);
            t.expect(embedded.has_value(), "start-end embed");
            const auto decoded = legacy::start_end::extractTextLSB(work);
            t.expect(decoded.has_value() && *decoded == text, std::format("start-end roundtrip channels={} depth={} length={}", spec[0], spec[1], text.size()));
        }
    }
}

void test_start_end_robustness(Runner& t) {
    const cv::Mat cover = slxtest::make_image(30, 30, 3, CV_8U, 9);
    t.expect(!legacy::start_end::extractTextLSB(cover).has_value(), "plain image fails on the start marker");

    cv::Mat huge = cover.clone();
    t.expect(legacy::start_end::embedTextLSB(huge, "abc").has_value(), "embed for corruption");
    auto huge_carrier = slx::wrap_carrier(huge, slx::ChannelOrder::Native);
    if (huge_carrier) {
        for (std::size_t bit = 16; bit < 48; ++bit) huge_carrier->set_low(bit, 1, 1);
    }
    const auto huge_result = legacy::start_end::extractTextLSB(huge);
    t.expect(!huge_result && huge_result.error().code == slx::Errc::Format, "length 0xFFFFFFFF is rejected without allocating");

    cv::Mat broken_end = cover.clone();
    t.expect(legacy::start_end::embedTextLSB(broken_end, "abc").has_value(), "embed for end marker corruption");
    auto end_carrier = slx::wrap_carrier(broken_end, slx::ChannelOrder::Native);
    if (end_carrier) {
        const std::size_t frame_bits = std::size_t{2 + 4 + 9 + 2} * 8U;
        const std::uint32_t flipped = end_carrier->low(frame_bits - 1, 1) ^ 1U;
        end_carrier->set_low(frame_bits - 1, 1, flipped);
    }
    const auto end_result = legacy::start_end::extractTextLSB(broken_end);
    t.expect(!end_result && end_result.error().message == "End marker mismatch.", "end marker corruption detected");

    cv::Mat tiny = slxtest::make_image(4, 4, 1, CV_8U, 1);
    const auto refused = legacy::start_end::embedTextLSB(tiny, "this will not fit");
    t.expect(!refused && refused.error().code == slx::Errc::Capacity, "start-end capacity refused");
    t.expect(!legacy::start_end::extractTextLSB(tiny).has_value(), "tiny carrier extraction fails cleanly");

    cv::Mat exact(8, 8, CV_8UC1, cv::Scalar::all(0));
    t.expect(legacy::start_end::embedTextLSB(exact, "").has_value(), "empty text fills the 8 byte frame of a 64 sample carrier exactly");
    cv::Mat one_short(7, 9, CV_8UC1, cv::Scalar::all(0));
    t.expect(!legacy::start_end::embedTextLSB(one_short, "x").has_value(), "frame larger than the carrier is refused");
    const auto empty = legacy::start_end::extractTextLSB(exact);
    t.expect(empty.has_value() && empty->empty(), "empty text roundtrip");
}

void test_image_lsb(Runner& t) {
    cv::Mat pattern(32, 32, CV_8UC3);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) pattern.at<cv::Vec3b>(y, x) = ((x / 4 + y / 4) % 2 == 0) ? cv::Vec3b{255, 255, 255} : cv::Vec3b{0, 0, 0};
    }

    for (const int channels : {1, 3, 4}) {
        const cv::Mat cover = slxtest::make_image(32, 32, channels, CV_8U, 12);
        cv::Mat work = cover.clone();
        const auto embedded = legacy::image_lsb::embedImageLSB(work, pattern);
        t.expect(embedded.has_value(), std::format("embed into {} channel carrier without overflow", channels));
        const auto hidden = legacy::image_lsb::extractImageLSB(work);
        t.expect(hidden.has_value() && hidden->size() == cover.size(), "extracted image has the carrier size");
        if (hidden) {
            bool match = true;
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 32; ++x) {
                    const bool bright = ((x / 4 + y / 4) % 2 == 0);
                    if (hidden->channels() == 1) match = match && (hidden->at<std::uint8_t>(y, x) == (bright ? 255 : 0));
                    else match = match && (hidden->at<cv::Vec3b>(y, x) == (bright ? cv::Vec3b{255, 255, 255} : cv::Vec3b{0, 0, 0}));
                }
            }
            t.expect(match, std::format("silhouette recovered from {} channel carrier", channels));
        }
        if (channels == 4) {
            bool alpha_same = true;
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 32; ++x) alpha_same = alpha_same && cover.at<cv::Vec4b>(y, x)[3] == work.at<cv::Vec4b>(y, x)[3];
            }
            t.expect(alpha_same, "alpha channel untouched");
        }
    }

    cv::Mat small_fg(5, 9, CV_8UC4, cv::Scalar(255, 255, 255, 128));
    cv::Mat work = slxtest::make_image(40, 60, 3, CV_8U, 13);
    t.expect(legacy::image_lsb::embedImageLSB(work, small_fg).has_value(), "smaller foreground is resized, not read out of bounds");
    cv::Mat gray_fg(50, 50, CV_16UC1, cv::Scalar(60000));
    t.expect(legacy::image_lsb::embedImageLSB(work, gray_fg).has_value(), "16-bit gray foreground accepted");
    cv::Mat empty_fg;
    t.expect(!legacy::image_lsb::embedImageLSB(work, empty_fg).has_value(), "empty foreground refused");
}

void test_legacy_fuzz(Runner& t) {
    std::mt19937 rng{77};
    constexpr std::array<int, 3> channel_options{1, 3, 4};
    std::size_t outcomes = 0;
    for (int i = 0; i < 400; ++i) {
        const int depth = (rng() % 4U) == 0U ? CV_16U : CV_8U;
        cv::Mat noise(1 + static_cast<int>(rng() % 40U), 1 + static_cast<int>(rng() % 40U), CV_MAKETYPE(depth, channel_options[rng() % 3U]));
        cv::randu(noise, cv::Scalar::all(0), cv::Scalar::all(255));
        outcomes += static_cast<std::size_t>(legacy::null_term::extractTextLSB(noise).has_value());
        outcomes += static_cast<std::size_t>(legacy::start_end::extractTextLSB(noise).has_value());
        outcomes += static_cast<std::size_t>(legacy::image_lsb::extractImageLSB(noise).has_value());
    }
    t.expect(outcomes >= 400, "all legacy extractors survive random carriers (null and image decoders accept any carrier)");

    std::size_t decoded_after_damage = 0;
    for (int i = 0; i < 200; ++i) {
        cv::Mat work = slxtest::make_image(20, 20, 3, CV_8U, 5);
        if (!legacy::start_end::embedTextLSB(work, "fuzz me").has_value()) continue;
        for (int flips = 0; flips < 12; ++flips) {
            const std::size_t where = rng() % 300U;
            work.data[where] = static_cast<std::uint8_t>(work.data[where] ^ 1U);
        }
        decoded_after_damage += static_cast<std::size_t>(legacy::start_end::extractTextLSB(work).has_value());
    }
    t.expect(decoded_after_damage < 200, "damaged start-end frames are mostly rejected and never fault");
}

constexpr std::array<slxtest::TestCase, 8> cases{{
    {"null_roundtrip_and_terminator", test_null_roundtrip_and_terminator},
    {"null_capacity_and_validation", test_null_capacity_and_validation},
    {"null_trailing_noise", test_null_ignores_trailing_noise},
    {"obfuscation", test_obfuscation},
    {"start_end_roundtrip", test_start_end_roundtrip},
    {"start_end_robustness", test_start_end_robustness},
    {"image_lsb", test_image_lsb},
    {"legacy_fuzz", test_legacy_fuzz},
}};

}

int main() { return slxtest::run_all(cases); }
