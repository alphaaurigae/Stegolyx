#ifndef SLX_CORE_CONTAINER_H
#define SLX_CORE_CONTAINER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Bytes.h"

namespace slx {

enum class EntryType : std::uint8_t { Text = 1, Image = 2, Binary = 3 };

inline constexpr std::size_t max_entries = 0xFFFF;
inline constexpr std::size_t max_name_bytes = 1024;
inline constexpr std::size_t container_prefix_bytes = 2;
inline constexpr std::size_t entry_fixed_bytes = 16;
inline constexpr std::size_t entry_checksummed_bytes = 12;

struct Entry {
    EntryType type{EntryType::Binary};
    std::string name;
    Bytes data;

    friend bool operator==(const Entry&, const Entry&) = default;
};

struct Container {
    std::vector<Entry> entries;

    friend bool operator==(const Container&, const Container&) = default;
};

[[nodiscard]] std::size_t serialized_size(const Container& container) noexcept;
[[nodiscard]] Result<Bytes> serialize(const Container& container);
[[nodiscard]] Result<Container> parse(ByteView bytes);
[[nodiscard]] std::string_view to_string(EntryType type) noexcept;
[[nodiscard]] std::string_view image_extension(ByteView data) noexcept;
[[nodiscard]] std::string safe_file_name(const Entry& entry, std::size_t index);

}

#endif
