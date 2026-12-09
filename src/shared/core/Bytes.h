#ifndef SLX_CORE_BYTES_H
#define SLX_CORE_BYTES_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/Error.h"

namespace slx {

using Bytes = std::vector<std::uint8_t>;
using ByteView = std::span<const std::uint8_t>;
using MutableBytes = std::span<std::uint8_t>;

class ByteWriter {
public:
    explicit ByteWriter(Bytes& sink) noexcept : sink_{&sink} {}

    void u8(std::uint8_t value) { sink_->push_back(value); }
    void u16(std::uint16_t value) { put(value, 2); }
    void u32(std::uint32_t value) { put(value, 4); }
    void u64(std::uint64_t value) { put(value, 8); }
    void bytes(ByteView view) { sink_->insert(sink_->end(), view.begin(), view.end()); }

private:
    void put(std::uint64_t value, unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            sink_->push_back(static_cast<std::uint8_t>((value >> (8U * i)) & 0xFFU));
        }
    }

    Bytes* sink_;
};

class ByteReader {
public:
    explicit ByteReader(ByteView source) noexcept : source_{source} {}

    [[nodiscard]] std::size_t remaining() const noexcept { return source_.size() - position_; }

    [[nodiscard]] Result<std::uint8_t> u8() {
        auto value = take(1);
        if (!value) return std::unexpected{std::move(value.error())};
        return static_cast<std::uint8_t>(*value);
    }

    [[nodiscard]] Result<std::uint16_t> u16() {
        auto value = take(2);
        if (!value) return std::unexpected{std::move(value.error())};
        return static_cast<std::uint16_t>(*value);
    }

    [[nodiscard]] Result<std::uint32_t> u32() {
        auto value = take(4);
        if (!value) return std::unexpected{std::move(value.error())};
        return static_cast<std::uint32_t>(*value);
    }

    [[nodiscard]] Result<std::uint64_t> u64() { return take(8); }

    [[nodiscard]] Result<ByteView> bytes(std::size_t count) {
        if (count > remaining()) return fail(Errc::Format, "truncated data");
        const ByteView view = source_.subspan(position_, count);
        position_ += count;
        return view;
    }

private:
    [[nodiscard]] Result<std::uint64_t> take(unsigned count) {
        if (count > remaining()) return fail(Errc::Format, "truncated data");
        std::uint64_t value = 0;
        for (unsigned i = 0; i < count; ++i) {
            value |= static_cast<std::uint64_t>(source_[position_ + i]) << (8U * i);
        }
        position_ += count;
        return value;
    }

    ByteView source_;
    std::size_t position_{0};
};

}

#endif
