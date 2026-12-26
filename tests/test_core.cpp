#include <array>
#include <cmath>
#include <limits>
#include <random>
#include <set>

#include <sodium.h>

#include "TestSupport.h"
#include "core/Analysis.h"
#include "core/BitIo.h"
#include "core/Carrier.h"
#include "core/Container.h"
#include "core/Crc32.h"
#include "core/Crypto.h"
#include "core/Embedder.h"
#include "core/Header.h"
#include "core/Permutation.h"
#include "core/SipHash.h"

using slxtest::Runner;

namespace {

slx::ByteView view_of(std::string_view text) {
    return slx::ByteView{reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

void test_crc32(Runner& t) {
    t.expect(slx::crc32(view_of("123456789")) == 0xCBF43926U, "crc32 check value");
    t.expect(slx::crc32({}) == 0U, "crc32 of empty input");
    const std::uint32_t part = slx::crc32(view_of("1234"));
    t.expect(slx::crc32(view_of("56789"), part) == 0xCBF43926U, "crc32 incremental");
}

void test_byte_reader(Runner& t) {
    const std::array<std::uint8_t, 7> data{1, 2, 3, 4, 5, 6, 7};
    slx::ByteReader reader{data};
    t.expect(reader.u8().value() == 1, "u8");
    t.expect(reader.u16().value() == 0x0302, "u16 little endian");
    t.expect(reader.u32().value() == 0x07060504U, "u32 little endian");
    t.expect(!reader.u8().has_value(), "read past end fails");
    t.expect(reader.remaining() == 0, "remaining");

    slx::ByteReader short_reader{std::span{data}.first(3)};
    t.expect(!short_reader.u32().has_value(), "u32 on 3 bytes fails");
    t.expect(!short_reader.bytes(4).has_value(), "bytes beyond end fails");
}

void test_header_roundtrip_and_corruption(Runner& t) {
    slx::Header header;
    header.algorithm = slx::Algorithm::AdaptiveLsb;
    header.planes = 3;
    header.flags = slx::flag_keyed;
    header.param = 77;
    header.stream_bytes = 0x0102030405ULL;
    for (std::size_t i = 0; i < header.salt.size(); ++i) header.salt[i] = static_cast<std::uint8_t>(i * 7 + 1);
    header.kdf = slx::KdfLevel::Moderate;

    const slx::Bytes raw = slx::encode_header(header);
    t.expect(raw.size() == slx::header_bytes, "header is 40 bytes");
    t.expect(raw[0] == 'S' && raw[1] == 'L' && raw[2] == 'X' && raw[3] == 1, "magic and version");
    const auto decoded = slx::decode_header(raw);
    t.expect(decoded.has_value() && *decoded == header, "header roundtrip");

    std::size_t accepted = 0;
    for (std::size_t byte = 0; byte < raw.size(); ++byte) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            slx::Bytes damaged = raw;
            damaged[byte] = static_cast<std::uint8_t>(damaged[byte] ^ (1U << bit));
            if (slx::decode_header(damaged).has_value()) ++accepted;
        }
    }
    t.expect(accepted == 0, "every single-bit header corruption is rejected");

    slx::Bytes wrong_magic = raw;
    wrong_magic[0] = 'X';
    const auto magic_result = slx::decode_header(wrong_magic);
    t.expect(!magic_result && magic_result.error().code == slx::Errc::Format, "bad magic reports Format");

    slx::Bytes bad_crc = raw;
    bad_crc[10] = static_cast<std::uint8_t>(bad_crc[10] ^ 0x40U);
    const auto crc_result = slx::decode_header(bad_crc);
    t.expect(!crc_result && crc_result.error().code == slx::Errc::Checksum, "bad crc reports Checksum");

    t.expect(!slx::decode_header(std::span{raw}.first(39)).has_value(), "short header rejected");

    slx::Header random_unkeyed;
    random_unkeyed.algorithm = slx::Algorithm::RandomLsb;
    t.expect(!slx::decode_header(slx::encode_header(random_unkeyed)).has_value(), "random-lsb without key flag rejected");
}

void test_container(Runner& t) {
    slx::Container container;
    container.entries.push_back({slx::EntryType::Text, "note.txt", {'h', 'i'}});
    container.entries.push_back({slx::EntryType::Binary, "", {}});
    container.entries.push_back({slx::EntryType::Image, "pic\xC3\xA4.png", slxtest::random_bytes(1000, 5)});

    const auto bytes = slx::serialize(container);
    t.expect(bytes.has_value(), "serialize");
    t.expect(bytes && bytes->size() == slx::serialized_size(container), "serialized_size matches");
    const auto parsed = slx::parse(*bytes);
    t.expect(parsed.has_value() && *parsed == container, "container roundtrip");

    std::size_t accepted_prefixes = 0;
    for (std::size_t length = 0; length < bytes->size(); ++length) {
        if (slx::parse(std::span{*bytes}.first(length)).has_value()) ++accepted_prefixes;
    }
    t.expect(accepted_prefixes == 0, "every truncation is rejected");

    slx::Bytes trailing = *bytes;
    trailing.push_back(0);
    t.expect(!slx::parse(trailing).has_value(), "trailing byte rejected");

    slx::Bytes damaged = *bytes;
    damaged[damaged.size() - 1] = static_cast<std::uint8_t>(damaged.back() ^ 1U);
    const auto checksum_result = slx::parse(damaged);
    t.expect(!checksum_result && checksum_result.error().code == slx::Errc::Checksum, "payload corruption caught by crc");

    for (const std::size_t offset : {std::size_t{2}, std::size_t{3}, std::size_t{4}, std::size_t{6}, std::size_t{18}, std::size_t{19}}) {
        slx::Bytes metadata = *bytes;
        metadata[offset] = static_cast<std::uint8_t>(metadata[offset] ^ 1U);
        t.expect(!slx::parse(metadata).has_value(), std::format("metadata bit flip at offset {} is detected", offset));
    }

    slx::Bytes huge{1, 0, 3, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    const auto huge_result = slx::parse(huge);
    t.expect(!huge_result && huge_result.error().code == slx::Errc::Format, "absurd length rejected without allocation");

    t.expect(!slx::parse(slx::Bytes{0, 0}).has_value(), "zero entries rejected");
    t.expect(!slx::serialize(slx::Container{}).has_value(), "empty container not serialisable");

    slx::Container long_name;
    long_name.entries.push_back({slx::EntryType::Text, std::string(slx::max_name_bytes + 1, 'a'), {1}});
    t.expect(!slx::serialize(long_name).has_value(), "overlong name rejected");
}

void test_safe_file_name(Runner& t) {
    const auto name = [](std::string raw) { return slx::safe_file_name({slx::EntryType::Binary, std::move(raw), {}}, 3); };
    t.expect(name("../../etc/passwd") == "passwd", "unix traversal stripped");
    t.expect(name("..\\..\\boot.ini") == "boot.ini", "windows traversal stripped");
    t.expect(name("/abs/path/file.txt") == "file.txt", "absolute path stripped");
    t.expect(name("..") == "entry3.bin", "dotdot replaced");
    t.expect(name(".") == "entry3.bin", "dot replaced");
    t.expect(name("") == "entry3.bin", "empty replaced");
    t.expect(name("a:b*c?.txt") == "a_b_c_.txt", "reserved characters replaced");
    t.expect(name(std::string("x\0y", 3)) == "x_y", "nul replaced");
    t.expect(name(std::string(500, 'a')).size() == 200, "length capped");
    t.expect(slx::safe_file_name({slx::EntryType::Text, "", {}}, 0) == "entry0.txt", "text default extension");
    const slx::Bytes png{0x89, 'P', 'N', 'G', 0, 0, 0, 0};
    t.expect(slx::safe_file_name({slx::EntryType::Image, "", png}, 1) == "entry1.png", "image extension sniffed");
}

void test_permutation(Runner& t) {
    slx::crypto::PermutationKey key{};
    for (std::size_t i = 0; i < key.size(); ++i) key[i] = static_cast<std::uint8_t>(i + 1);
    slx::crypto::PermutationKey other = key;
    other[0] ^= 0xFFU;

    for (const std::uint64_t domain : {1ULL, 2ULL, 3ULL, 5ULL, 7ULL, 8ULL, 9ULL, 100ULL, 255ULL, 256ULL, 257ULL, 1000ULL, 4099ULL}) {
        const slx::KeyedPermutation permutation{domain, key};
        std::set<std::uint64_t> seen;
        bool in_range = true;
        for (std::uint64_t i = 0; i < domain; ++i) {
            const std::uint64_t mapped = permutation(i);
            in_range = in_range && mapped < domain;
            seen.insert(mapped);
        }
        t.expect(in_range && seen.size() == domain, std::format("bijection for domain {}", domain));
    }

    const slx::KeyedPermutation a{1000, key};
    const slx::KeyedPermutation b{1000, key};
    const slx::KeyedPermutation c{1000, other};
    std::size_t same = 0;
    std::size_t fixed = 0;
    bool deterministic = true;
    for (std::uint64_t i = 0; i < 1000; ++i) {
        deterministic = deterministic && a(i) == b(i);
        if (a(i) == c(i)) ++same;
        if (a(i) == i) ++fixed;
    }
    t.expect(deterministic, "permutation is deterministic");
    t.expect(same < 20, "different keys give different permutations");
    t.expect(fixed < 20, "permutation is not near-identity");

    const slx::KeyedPermutation large{std::uint64_t{1} << 31, key};
    t.expect(large(0) < (std::uint64_t{1} << 31) && large((std::uint64_t{1} << 31) - 1) < (std::uint64_t{1} << 31), "large domain stays in range");
}

void test_siphash_vector(Runner& t) {
    t.expect(slx::crypto::init().has_value(), "libsodium init");
    std::array<std::uint8_t, 16> key{};
    for (std::size_t i = 0; i < key.size(); ++i) key[i] = static_cast<std::uint8_t>(i);
    const auto load = [](const std::uint8_t* bytes) {
        std::uint64_t value = 0;
        for (unsigned i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(bytes[i]) << (8U * i);
        return value;
    };
    t.expect(slx::siphash24_u64(load(key.data()), load(key.data() + 8), 0x0706050403020100ULL) == 0x93F5F5799A932462ULL,
             "SipHash-2-4 reference vector for the 8-byte message 00..07");

    std::mt19937_64 rng{12345};
    std::size_t mismatches = 0;
    for (int i = 0; i < 2000; ++i) {
        std::array<std::uint8_t, 16> random_key{};
        for (std::uint8_t& b : random_key) b = static_cast<std::uint8_t>(rng());
        const std::uint64_t message = rng();
        std::array<std::uint8_t, 8> input{};
        for (unsigned j = 0; j < 8; ++j) input[j] = static_cast<std::uint8_t>((message >> (8U * j)) & 0xFFU);
        std::array<std::uint8_t, crypto_shorthash_BYTES> digest{};
        crypto_shorthash(digest.data(), input.data(), input.size(), random_key.data());
        if (load(digest.data()) != slx::siphash24_u64(load(random_key.data()), load(random_key.data() + 8), message)) ++mismatches;
    }
    t.expect(mismatches == 0, "inlined SipHash matches libsodium crypto_shorthash on 2000 random inputs");
}

void test_crypto(Runner& t) {
    std::array<std::uint8_t, slx::salt_bytes> salt{};
    for (std::size_t i = 0; i < salt.size(); ++i) salt[i] = static_cast<std::uint8_t>(i * 3);
    auto keys = slx::crypto::Keys::derive("correct horse", salt, slx::KdfLevel::Interactive);
    auto same = slx::crypto::Keys::derive("correct horse", salt, slx::KdfLevel::Interactive);
    auto wrong = slx::crypto::Keys::derive("correct horse!", salt, slx::KdfLevel::Interactive);
    t.expect(keys && same && wrong, "key derivation");
    if (!keys || !same || !wrong) return;
    t.expect(keys->aead() == same->aead() && keys->permutation() == same->permutation(), "derivation is deterministic");
    t.expect(keys->aead() != wrong->aead() && keys->permutation() != wrong->permutation(), "passphrase changes keys");
    t.expect(!slx::crypto::Keys::derive("", salt, slx::KdfLevel::Interactive).has_value(), "empty passphrase rejected");

    const slx::Bytes plain = slxtest::random_bytes(777, 9);
    const slx::Bytes aad{1, 2, 3};
    const auto sealed = slx::crypto::seal(keys->aead(), aad, plain);
    t.expect(sealed && sealed->size() == plain.size() + slx::crypto::seal_overhead, "seal size");
    if (!sealed) return;
    const auto opened = slx::crypto::open(keys->aead(), aad, *sealed);
    t.expect(opened && *opened == plain, "seal/open roundtrip");
    t.expect(!slx::crypto::open(wrong->aead(), aad, *sealed).has_value(), "wrong key fails");
    t.expect(!slx::crypto::open(keys->aead(), slx::Bytes{1, 2, 4}, *sealed).has_value(), "wrong aad fails");
    slx::Bytes tampered = *sealed;
    tampered[40] = static_cast<std::uint8_t>(tampered[40] ^ 1U);
    t.expect(!slx::crypto::open(keys->aead(), aad, tampered).has_value(), "tampered ciphertext fails");
    t.expect(!slx::crypto::open(keys->aead(), aad, std::span{*sealed}.first(10)).has_value(), "short sealed data fails");
    const auto second = slx::crypto::seal(keys->aead(), aad, plain);
    t.expect(second && *second != *sealed, "fresh nonce per seal");
}

void test_statistics(Runner& t) {
    t.expect(std::fabs(slx::chi_square_survival(3.841458820694124, 1) - 0.05) < 1e-6, "chi2 survival df=1");
    t.expect(std::fabs(slx::chi_square_survival(18.307038053275146, 10) - 0.05) < 1e-6, "chi2 survival df=10");
    t.expect(std::fabs(slx::chi_square_survival(4.605170185988092, 2) - 0.1) < 1e-9, "chi2 survival df=2");
    t.expect(std::fabs(slx::chi_square_survival(124.34, 100) - 0.05) < 2e-4, "chi2 survival df=100");
    t.expect(slx::chi_square_survival(0.0, 7) == 1.0, "chi2 survival at zero");
    t.expect(std::fabs(slx::chi_square_survival(32767.0, 32767) - 0.4989610716) < 1e-8, "chi2 survival converges for 16-bit dof");
    t.expect(std::isnan(slx::chi_square_survival(1.0, 0)), "chi2 survival df=0 is NaN");
}

void test_bit_io(Runner& t) {
    for (unsigned planes = 1; planes <= slx::max_planes; ++planes) {
        for (const std::size_t length : {std::size_t{0}, std::size_t{1}, std::size_t{7}, std::size_t{64}, std::size_t{101}}) {
            cv::Mat image = slxtest::make_image(40, 40, 3, CV_8U, 3);
            const cv::Mat original = image.clone();
            auto carrier = slx::wrap_carrier(image);
            if (!carrier) {
                t.expect(false, "wrap");
                continue;
            }
            const slx::Bytes data = slxtest::random_bytes(length, 11 + planes);
            const auto map = [](std::size_t group) noexcept { return group * 2 + 5; };
            slx::write_bits(*carrier, data, planes, map);
            slx::Bytes back(length);
            slx::read_bits(*carrier, back, planes, map);
            t.expect(back == data, std::format("bit io roundtrip planes={} length={}", planes, length));
            const unsigned limit = 1U << planes;
            t.expect(cv::norm(image, original, cv::NORM_INF) < limit, "only low planes modified");
        }
    }
    t.expect(slx::groups_for(3, 2) == 12 && slx::groups_for(1, 3) == 3 && slx::groups_for(0, 4) == 0, "groups_for");
    t.expect(slx::max_stream_bytes(slx::header_samples, 1) == 0 && slx::max_stream_bytes(slx::header_samples + 16, 1) == 2, "max_stream_bytes");
}

void test_carrier_validation(Runner& t) {
    cv::Mat floating(10, 10, CV_32FC3, cv::Scalar::all(0));
    t.expect(!slx::wrap_carrier(floating).has_value(), "float carrier rejected");
    cv::Mat two(10, 10, CV_8UC2, cv::Scalar::all(0));
    t.expect(!slx::wrap_carrier(two).has_value(), "two channel carrier rejected");
    cv::Mat empty;
    t.expect(!slx::wrap_carrier(empty).has_value(), "empty carrier rejected");
    cv::Mat base = slxtest::make_image(20, 20, 3, CV_8U, 1);
    cv::Mat roi = base(cv::Rect(2, 2, 10, 10));
    t.expect(!slx::wrap_carrier(roi).has_value(), "non-contiguous carrier rejected");
    cv::Mat rgb = slxtest::make_image(4, 4, 3, CV_8U, 1);
    auto carrier = slx::wrap_carrier(rgb);
    t.expect(carrier && carrier->samples() == 48, "sample count");
    if (carrier) {
        carrier->set_low(0, 1, 1);
        carrier->set_low(1, 1, 0);
        carrier->set_low(2, 1, 1);
        t.expect((rgb.at<cv::Vec3b>(0, 0)[2] & 1) == 1 && (rgb.at<cv::Vec3b>(0, 0)[1] & 1) == 0 && (rgb.at<cv::Vec3b>(0, 0)[0] & 1) == 1,
                 "canonical channel order is RGB on BGR storage");
    }
    cv::Mat wide = slxtest::make_image(4, 4, 3, CV_16U, 1);
    const cv::Mat wide_before = wide.clone();
    auto wide_carrier = slx::wrap_carrier(wide);
    if (wide_carrier) {
        for (std::size_t s = 0; s < wide_carrier->samples(); ++s) wide_carrier->set_low(s, 4, 0xF);
        t.expect(cv::norm(wide, wide_before, cv::NORM_INF) <= 15.0, "16-bit embedding only touches the low byte");
        t.expect(wide_carrier->stable(0, 4) == (wide_carrier->value(0) >> 8U), "16-bit stable value is the high byte");
    }
}

constexpr std::array<slxtest::TestCase, 11> cases{{
    {"crc32", test_crc32},
    {"byte_reader", test_byte_reader},
    {"header", test_header_roundtrip_and_corruption},
    {"container", test_container},
    {"safe_file_name", test_safe_file_name},
    {"permutation", test_permutation},
    {"siphash_vector", test_siphash_vector},
    {"crypto", test_crypto},
    {"statistics", test_statistics},
    {"bit_io", test_bit_io},
    {"carrier_validation", test_carrier_validation},
}};

}

int main() { return slxtest::run_all(cases); }
