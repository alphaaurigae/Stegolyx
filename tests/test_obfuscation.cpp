#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>

#include "TestSupport.h"
#include "obv.h"

using slxtest::Runner;

namespace {

void test_obfuscation_map(Runner& t) {
    std::set<char32_t> keys;
    std::set<std::string_view> values;
    bool valid_sequences = true;
    bool tag_range = true;

    for (const legacy::ObfuscationEntry& entry : legacy::obfuscationMap) {
        keys.insert(entry.plain);
        values.insert(entry.encoded);
        const auto decoded = legacy::decodeUtf8At(entry.encoded, 0);
        valid_sequences = valid_sequences && entry.encoded.size() == 4U && decoded && decoded->length == 4U;
        tag_range = tag_range && decoded && decoded->value >= 0xE0000U && decoded->value <= 0xE0FFFU;
    }

    t.expect(legacy::obfuscationMap.size() == 192U, "mapping contains all configured ASCII, whitespace and typography entries");
    t.expect(keys.size() == legacy::obfuscationMap.size(), "mapping keys are unique");
    t.expect(values.size() == legacy::obfuscationMap.size(), "encoded sequences are unique");
    t.expect(valid_sequences, "all encoded values are valid four-byte UTF-8");
    t.expect(tag_range, "all encoded values are in the Unicode tag range");
}

void test_mapping_roundtrip(Runner& t) {
    std::string original;
    for (const legacy::ObfuscationEntry& entry : legacy::obfuscationMap) {
        legacy::appendUtf8(original, entry.plain);
    }

    const std::string encoded = legacy::obfuscateText(original);
    const std::string decoded = legacy::deobfuscateText(encoded);
    t.expect(decoded == original, "every mapped code point round-trips");
    t.expect(encoded != original, "obfuscation changes mapped text");
}

void test_unmapped_unicode_preservation(Runner& t) {
    const std::string unmapped = "äöüÄÖÜßẞéœčłąę😀";
    t.expect(legacy::obfuscateText(unmapped) == unmapped, "unmapped Unicode code points pass through unchanged");

    const std::string mixed = "Aäöü€";
    t.expect(legacy::deobfuscateText(legacy::obfuscateText(mixed)) == mixed,
             "unmapped Unicode code points survive alongside mapped ASCII and typography");
}

void test_invalid_utf8_preservation(Runner& t) {
    const std::string invalid{"\xF0\x28\x8C\x28\xE2\x80", 6};
    const std::string encoded = legacy::obfuscateText(invalid);
    t.expect(legacy::deobfuscateText(encoded) == invalid, "invalid and truncated UTF-8 bytes survive an encode/decode roundtrip");
}

constexpr std::array<slxtest::TestCase, 4> cases{{
    {"obfuscation_map", test_obfuscation_map},
    {"mapping_roundtrip", test_mapping_roundtrip},
    {"unmapped_unicode_preservation", test_unmapped_unicode_preservation},
    {"invalid_utf8_preservation", test_invalid_utf8_preservation},
}};

}

int main() { return slxtest::run_all(cases); }
