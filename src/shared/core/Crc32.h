#ifndef SLX_CORE_CRC32_H
#define SLX_CORE_CRC32_H

#include <cstdint>

#include "core/Bytes.h"

namespace slx {

[[nodiscard]] std::uint32_t crc32(ByteView data, std::uint32_t previous = 0) noexcept;

}

#endif
