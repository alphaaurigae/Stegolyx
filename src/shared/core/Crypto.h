#ifndef SLX_CORE_CRYPTO_H
#define SLX_CORE_CRYPTO_H

#include <array>
#include <cstdint>
#include <string_view>

#include "core/Bytes.h"
#include "core/Header.h"

namespace slx::crypto {

inline constexpr std::size_t nonce_bytes = 24;
inline constexpr std::size_t tag_bytes = 16;
inline constexpr std::size_t seal_overhead = nonce_bytes + tag_bytes;

using PermutationKey = std::array<std::uint8_t, 16>;
using AeadKey = std::array<std::uint8_t, 32>;

class Keys {
public:
    Keys() = default;
    Keys(const Keys&) = delete;
    Keys& operator=(const Keys&) = delete;
    Keys(Keys&& other) noexcept;
    Keys& operator=(Keys&& other) noexcept;
    ~Keys();

    [[nodiscard]] const AeadKey& aead() const noexcept { return aead_; }
    [[nodiscard]] const PermutationKey& permutation() const noexcept { return permutation_; }

    [[nodiscard]] static Result<Keys> derive(std::string_view passphrase, const std::array<std::uint8_t, salt_bytes>& salt, KdfLevel level);

private:
    void wipe() noexcept;

    AeadKey aead_{};
    PermutationKey permutation_{};
};

[[nodiscard]] Result<void> init() noexcept;
void random_bytes(MutableBytes out) noexcept;
[[nodiscard]] Result<Bytes> seal(const AeadKey& key, ByteView aad, ByteView plaintext);
[[nodiscard]] Result<Bytes> open(const AeadKey& key, ByteView aad, ByteView sealed);

}

#endif
