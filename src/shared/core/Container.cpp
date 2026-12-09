#include "core/Container.h"

#include <algorithm>
#include <initializer_list>
#include <limits>

#include <format>

#include "core/Crc32.h"

namespace slx {

std::size_t serialized_size(const Container& container) noexcept {
    std::size_t total = container_prefix_bytes;
    for (const Entry& entry : container.entries) total += entry_fixed_bytes + entry.name.size() + entry.data.size();
    return total;
}

Result<Bytes> serialize(const Container& container) {
    if (container.entries.empty()) return fail(Errc::Argument, "nothing to embed");
    if (container.entries.size() > max_entries) return fail(Errc::Argument, "too many entries");

    Bytes out;
    out.reserve(serialized_size(container));
    ByteWriter writer{out};
    writer.u16(static_cast<std::uint16_t>(container.entries.size()));
    for (const Entry& entry : container.entries) {
        if (entry.name.size() > max_name_bytes) return failf(Errc::Argument, "entry name longer than {} bytes", max_name_bytes);
        const ByteView name{reinterpret_cast<const std::uint8_t*>(entry.name.data()), entry.name.size()};
        const std::size_t start = out.size();
        writer.u8(static_cast<std::uint8_t>(entry.type));
        writer.u8(0);
        writer.u16(static_cast<std::uint16_t>(entry.name.size()));
        writer.u64(entry.data.size());
        std::uint32_t checksum = crc32(ByteView{out}.subspan(start, entry_checksummed_bytes));
        checksum = crc32(name, checksum);
        checksum = crc32(ByteView{entry.data}, checksum);
        writer.u32(checksum);
        writer.bytes(name);
        writer.bytes(ByteView{entry.data});
    }
    return out;
}

Result<Container> parse(ByteView bytes) {
    ByteReader reader{bytes};
    auto count = reader.u16();
    if (!count) return std::unexpected{std::move(count.error())};
    if (*count == 0) return fail(Errc::Format, "container holds no entries");

    Container container;
    container.entries.reserve(std::min<std::size_t>(*count, reader.remaining() / entry_fixed_bytes));
    for (std::size_t index = 0; index < *count; ++index) {
        const auto fixed = reader.bytes(entry_checksummed_bytes);
        if (!fixed) return failf(Errc::Format, "entry {} header truncated", index);
        ByteReader fields{*fixed};
        const auto type = fields.u8();
        const auto flags = fields.u8();
        const auto name_size = fields.u16();
        const auto data_size = fields.u64();
        const auto checksum = reader.u32();
        if (!type || !flags || !name_size || !data_size || !checksum) return failf(Errc::Format, "entry {} header truncated", index);
        if (*type < 1 || *type > 3) return failf(Errc::Unsupported, "entry {} has unknown type {}", index, *type);
        if (*flags != 0) return failf(Errc::Unsupported, "entry {} has unknown flags", index);
        if (*name_size > max_name_bytes) return failf(Errc::Format, "entry {} name too long", index);
        if (*data_size > reader.remaining()) return failf(Errc::Format, "entry {} length exceeds container", index);

        const auto name = reader.bytes(*name_size);
        if (!name) return failf(Errc::Format, "entry {} name truncated", index);
        const auto data = reader.bytes(static_cast<std::size_t>(*data_size));
        if (!data) return failf(Errc::Format, "entry {} data truncated", index);
        std::uint32_t computed = crc32(*fixed);
        computed = crc32(*name, computed);
        computed = crc32(*data, computed);
        if (computed != *checksum) return failf(Errc::Checksum, "entry {} checksum mismatch", index);

        Entry entry;
        entry.type = static_cast<EntryType>(*type);
        entry.name.assign(reinterpret_cast<const char*>(name->data()), name->size());
        entry.data.assign(data->begin(), data->end());
        container.entries.push_back(std::move(entry));
    }
    if (reader.remaining() != 0) return fail(Errc::Format, "trailing bytes after last entry");
    return container;
}

std::string_view to_string(EntryType type) noexcept {
    switch (type) {
        case EntryType::Text: return "text";
        case EntryType::Image: return "image";
        case EntryType::Binary: return "binary";
    }
    return "unknown";
}

std::string_view image_extension(ByteView data) noexcept {
    const auto starts = [&](std::initializer_list<std::uint8_t> magic) {
        return data.size() >= magic.size() && std::equal(magic.begin(), magic.end(), data.begin());
    };
    if (starts({0x89, 'P', 'N', 'G'})) return ".png";
    if (starts({0xFF, 0xD8, 0xFF})) return ".jpg";
    if (starts({'B', 'M'})) return ".bmp";
    if (starts({'G', 'I', 'F', '8'})) return ".gif";
    if (starts({'I', 'I', 0x2A, 0x00}) || starts({'M', 'M', 0x00, 0x2A})) return ".tif";
    if (starts({'R', 'I', 'F', 'F'}) && data.size() >= 12 && data[8] == 'W' && data[9] == 'E') return ".webp";
    return ".img";
}

std::string safe_file_name(const Entry& entry, std::size_t index) {
    std::string base = entry.name;
    if (const auto slash = base.find_last_of("/\\"); slash != std::string::npos) base.erase(0, slash + 1);
    for (char& c : base) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20U || u == 0x7FU || std::string_view{"<>:\"|?*"}.find(c) != std::string_view::npos) c = '_';
    }
    if (base.size() > 200) base.resize(200);
    if (base.empty() || base == "." || base == "..") {
        std::string_view extension = ".bin";
        if (entry.type == EntryType::Text) extension = ".txt";
        else if (entry.type == EntryType::Image) extension = image_extension(entry.data);
        base = std::format("entry{}{}", index, extension);
    }
    return base;
}

}
