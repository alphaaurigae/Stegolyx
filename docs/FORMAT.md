# Stegolyx container format (SLX1)

All integers are little-endian. Bits are packed MSB first. Samples are numbered row-major, pixel by pixel, channel by channel in **RGB(A)** order (OpenCV's BGR storage is remapped; gray is a single channel). For 16-bit carriers only the **low byte** of a sample is ever modified.

## Placement primitives

- `plane group`: `k` stream bits (`1 <= k <= 4`) are written into the low `k` bits of one sample, first stream bit in the most significant of the `k` bits. The last group is zero padded.
- The **header** always uses `k = 1` and samples `0..319`.
- The **payload** starts after the header (sample 320 and up) and uses the `k` declared in the header.

| Algorithm id | Name | Payload slot `g` is stored in sample |
|---|---|---|
| 1 | `lsb` | `320 + g` |
| 2 | `random-lsb` | `320 + P(g)`, `P` = keyed permutation of `[0, samples-320)` |
| 3 | `adaptive-lsb` | the `g`-th sample (in order, after 320) whose complexity is `>= threshold` |

With `k = 1`, unkeyed `lsb` on an RGB(A) image is equivalent to `b1,rgb(a),msb,xy` (by construction; verified with an independent Python decoder).

### Adaptive complexity

`stable(s)` is the sample value shifted right by `k` (8-bit) or the high byte (16-bit); it is invariant under embedding. `complexity(s)` is the sum of `|stable(s) - stable(n)|` over the existing left/right/up/down neighbours of the same channel, saturated at 255. The embedder picks the largest `threshold` that still leaves enough eligible samples and stores it in the header (`param`).

### Random permutation

Alternating (unbalanced) Feistel network over `b = bit_width(domain-1)` bits split into `floor(b/2)` / `ceil(b/2)` bits, 8 rounds, round function SipHash-2-4 keyed with the 16-byte permutation subkey over the 8-byte word `half | (round << 56)`, truncated to the width of the half being updated. Indices that land outside the domain are re-encrypted (cycle walking).

## Header (40 bytes, at samples 0..319)

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `53 4C 58 01` (`SLX`, format version 1) |
| 4 | 1 | algorithm id |
| 5 | 1 | planes `k` (`1..4`) |
| 6 | 1 | flags: bit 0 = keyed (encrypted) |
| 7 | 1 | param (adaptive threshold, else 0) |
| 8 | 8 | stream length in bytes |
| 16 | 16 | Argon2id salt (zero when unkeyed) |
| 32 | 1 | KDF level: 0 interactive, 1 moderate, 2 sensitive |
| 33 | 3 | reserved, must be zero |
| 36 | 4 | CRC-32 (IEEE, zlib compatible) of bytes 0..35 |

## Stream

Unkeyed: the container. Keyed: `nonce(24) || XChaCha20-Poly1305-IETF(container) || tag(16)`; key = subkey 1 of Argon2id(passphrase, salt), associated data = header bytes 0..35. Subkeys come from `crypto_kdf_derive_from_key` (contexts `SLXaead1` id 1, `SLXperm1` id 2). KDF costs are libsodium's interactive (2 passes, 64 MiB), moderate (3, 256 MiB) and sensitive (4, 1 GiB) presets.

## Container

```text
u16 entry_count (1..65535)
entry * entry_count:
  u8  type        1 text, 2 image, 3 binary
  u8  flags       0
  u16 name_length (<= 1024)
  u64 data_length
  u32 crc32       over the 12 bytes above, then name, then data
  name bytes (UTF-8, untrusted: sanitised before it is used as a file name)
  data bytes
```

Image entries hold the **original encoded file** (PNG, JPEG, ...) byte for byte, so metadata and any payload nested inside survive. The container must be consumed exactly; trailing bytes are an error.

## Text and Unicode handling

Text entry data is stored as an opaque byte sequence. The current `lsb`, `random-lsb`, and `adaptive-lsb` implementations do not decode, normalize, transliterate, or obfuscate text. They carry the container bytes and extraction returns those bytes unchanged. UTF-8 is the expected representation for human-readable text, but the container does not require the text payload itself to be valid UTF-8.

The Unicode obfuscation table in `src/shared/obv.h` is separate from the SLX1 container and is used by the retained `legacy-startend` method only. It has 192 `char32_t` keys: printable ASCII, tab, line feed, carriage return, and selected currency, typographical, and mathematical symbols. Mapped values are four-byte UTF-8 sequences corresponding to U+E0020–U+E00DF. Unmapped valid Unicode code points and malformed UTF-8 bytes pass through unchanged. The mapped range is default-ignorable, but applications may remove or alter such characters.

The current mapping replaces the earlier 95-entry, three-byte mapping. `legacy-startend` payloads encoded with the earlier mapping are not compatible with the current decoder. The SLX1 container format does not use either mapping version.

## Capacity

`floor((samples - 320) * k / 8)` stream bytes. Overhead: 2 bytes plus 16 bytes and the name per entry, plus 40 bytes when keyed.

## Retained legacy formats

These methods use native BGR(A) order, one plane, and sequential samples starting at sample 0. They are separate from the SLX1 container algorithms.

- `legacy-null`: printable ASCII bytes followed by one `00` byte; the decoder stops at `00`, at any non-printable byte, or at the end of the carrier.
- `legacy-startend`: `20 2E`, 4-byte **big-endian** length, text processed by the current obfuscation mapping, then `C2 AD`. Input already containing U+E0020–U+E00DF is refused because it cannot be restored. The mapping is not backward-compatible with the earlier 95-entry table.
- `legacy-image`: for each pixel the LSB of B, G, R holds the most significant bit of the resized foreground's B, G, R; alpha is untouched; no header.
