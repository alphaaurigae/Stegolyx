#include "core/Crypto.h"

#include <sodium.h>

#include <array>
#include <cstdlib>
#include <limits>

namespace slx::crypto {

namespace {

constexpr std::array<char, 8> aead_context{'S', 'L', 'X', 'a', 'e', 'a', 'd', '1'};
constexpr std::array<char, 8> permutation_context{'S', 'L', 'X', 'p', 'e', 'r', 'm', '1'};

struct KdfCost {
    unsigned long long ops;
    std::size_t memory;
};

constexpr KdfCost cost_for(KdfLevel level) noexcept {
    switch (level) {
        case KdfLevel::Interactive: return {.ops = crypto_pwhash_OPSLIMIT_INTERACTIVE, .memory = crypto_pwhash_MEMLIMIT_INTERACTIVE};
        case KdfLevel::Moderate: return {.ops = crypto_pwhash_OPSLIMIT_MODERATE, .memory = crypto_pwhash_MEMLIMIT_MODERATE};
        case KdfLevel::Sensitive: return {.ops = crypto_pwhash_OPSLIMIT_SENSITIVE, .memory = crypto_pwhash_MEMLIMIT_SENSITIVE};
    }
    return {.ops = crypto_pwhash_OPSLIMIT_SENSITIVE, .memory = crypto_pwhash_MEMLIMIT_SENSITIVE};
}

}

Keys::Keys(Keys&& other) noexcept : aead_{other.aead_}, permutation_{other.permutation_} { other.wipe(); }

Keys& Keys::operator=(Keys&& other) noexcept {
    if (this != &other) {
        aead_ = other.aead_;
        permutation_ = other.permutation_;
        other.wipe();
    }
    return *this;
}

Keys::~Keys() { wipe(); }

void Keys::wipe() noexcept {
    sodium_memzero(aead_.data(), aead_.size());
    sodium_memzero(permutation_.data(), permutation_.size());
}

Result<Keys> Keys::derive(std::string_view passphrase, const std::array<std::uint8_t, salt_bytes>& salt, KdfLevel level) {
    if (auto ready = init(); !ready) return std::unexpected{std::move(ready.error())};
    if (passphrase.empty()) return fail(Errc::Key, "empty passphrase");
    static_assert(salt_bytes == crypto_pwhash_SALTBYTES);

    std::array<std::uint8_t, crypto_kdf_KEYBYTES> master{};
    const KdfCost cost = cost_for(level);
    if (crypto_pwhash(master.data(), master.size(), passphrase.data(), passphrase.size(), salt.data(), cost.ops, cost.memory,
                      crypto_pwhash_ALG_ARGON2ID13) != 0) {
        sodium_memzero(master.data(), master.size());
        return fail(Errc::Crypto, "key derivation failed (out of memory?)");
    }

    Keys keys;
    const int a = crypto_kdf_derive_from_key(keys.aead_.data(), keys.aead_.size(), 1, aead_context.data(), master.data());
    const int p = crypto_kdf_derive_from_key(keys.permutation_.data(), keys.permutation_.size(), 2, permutation_context.data(), master.data());
    sodium_memzero(master.data(), master.size());
    if (a != 0 || p != 0) return fail(Errc::Crypto, "subkey derivation failed");
    return keys;
}

Result<void> init() noexcept {
    static const int status = sodium_init();
    if (status < 0) return fail(Errc::Crypto, "libsodium initialisation failed");
    return {};
}

void random_bytes(MutableBytes out) noexcept {
    if (!init()) std::abort();
    randombytes_buf(out.data(), out.size());
}

Result<Bytes> seal(const AeadKey& key, ByteView aad, ByteView plaintext) {
    if (auto ready = init(); !ready) return std::unexpected{std::move(ready.error())};
    static_assert(nonce_bytes == crypto_aead_xchacha20poly1305_ietf_NPUBBYTES);
    static_assert(tag_bytes == crypto_aead_xchacha20poly1305_ietf_ABYTES);
    if (plaintext.size() > std::numeric_limits<std::size_t>::max() - seal_overhead) return fail(Errc::Capacity, "plaintext too large");

    Bytes out(nonce_bytes + plaintext.size() + tag_bytes);
    randombytes_buf(out.data(), nonce_bytes);
    unsigned long long written = 0;
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(out.data() + nonce_bytes, &written, plaintext.data(), plaintext.size(), aad.data(),
                                                   aad.size(), nullptr, out.data(), key.data()) != 0) {
        return fail(Errc::Crypto, "encryption failed");
    }
    out.resize(nonce_bytes + static_cast<std::size_t>(written));
    return out;
}

Result<Bytes> open(const AeadKey& key, ByteView aad, ByteView sealed) {
    if (auto ready = init(); !ready) return std::unexpected{std::move(ready.error())};
    if (sealed.size() < seal_overhead) return fail(Errc::Format, "sealed stream shorter than nonce and tag");

    const ByteView nonce = sealed.first(nonce_bytes);
    const ByteView cipher = sealed.subspan(nonce_bytes);
    Bytes out(cipher.size() - tag_bytes);
    unsigned long long written = 0;
    if (crypto_aead_xchacha20poly1305_ietf_decrypt(out.data(), &written, nullptr, cipher.data(), cipher.size(), aad.data(), aad.size(),
                                                   nonce.data(), key.data()) != 0) {
        return fail(Errc::Crypto, "authentication failed: wrong passphrase or damaged data");
    }
    out.resize(static_cast<std::size_t>(written));
    return out;
}

}
