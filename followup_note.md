# Stegolyx - follow-up note

## 1. State after round 1

Built and tested on Ubuntu 24.04.5 with clang-20, g++-13 and g++-14, always with your full sanitizer set (ASan, UBSan, leak, bounds, ...), hardening flags and `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast`: zero compiler warnings, zero clang-tidy-20 findings on `src/` and `tests/` (config in `.clang-tidy`).

| Area | Result |
|---|---|
| Unit / round-trip / legacy suites | 132 + 256 + 98 checks, all pass on all three compilers |
| CLI end-to-end (`tests/test_cli.sh`) | 58 checks, shellcheck clean |
| `./build_cmake.sh` (your flow) | clean, configure, build, CTest, `test_lsb.sh` -> exit 0 |
| Format spec vs. independent decoder | Python/PIL decoder (no shared code) reads CLI output: header, CRC, packing, channel order agree |
| Legacy compatibility vs. original code | `legacy-startend`: **byte-identical PNGs** to the original encoder, cross-decoding works both ways. `legacy-null`: differs only in the 8 terminator bits the original never wrote; cross-decoding works both ways |
| Fuzz-style tests | random bit flips in stego images, random noise carriers, forged headers: clean errors, no sanitizer findings |
| Performance (24 MP RGB, 4 MiB payload, g++ -O2) | `lsb` 0.13 s, keyed 0.17 s, `adaptive-lsb` 0.8 s, `random-lsb` 12 s |

What the fuzz tests caught: my first container design CRC'd only the entry data, so a bit flip in an entry's type or name decoded "successfully" to different metadata. The CRC now covers header + name + data.

Bugs found in the original code and their fixes: `docs/ANALYSIS.md`. Format: `docs/FORMAT.md`.

## 2. Things I assumed or decided (please confirm or reverse)

1. **`-method lsb` now means the new SLX1 container.** Old null-terminated images need `-method legacy-null`. Extraction auto-detects the new format and prints a hint otherwise. (Follows the earlier research proposal.)
2. **`legacy-image` embeds the foreground's most significant bit** (a 1-bit silhouette), resized to the carrier. The original embedded the foreground's *least* significant bit, which yields noise; I assumed the intent was a recoverable silhouette. Extraction returns a carrier-sized image.
3. **`legacy-null` refuses non-printable text at embed time** instead of silently truncating at decode. The old decoder rule (stop at NUL or non-printable) is preserved so old images still decode.
4. **Compiler baseline raised to clang >= 19 / g++ >= 13.** Clang 18 (Ubuntu 24.04 default) reports `__cpp_concepts` 201907, so libstdc++'s `<expected>` is empty; libc++ is not usable because Ubuntu's OpenCV is built against libstdc++. `USE_CLANG` stays ON by default, so a stock 24.04 box needs `apt install clang-20` or `-DUSE_CLANG=OFF`; configure says so.
5. **New dependency libsodium** (Argon2id, XChaCha20-Poly1305, CSPRNG). It is not on your preferred-library list; see Q2.
6. **Removed unused link libs** `z ssl crypto boost_system boost_thread boost_filesystem` and the full OpenCV module list (now `core imgcodecs imgproc`). Boost is against your policy and nothing used it.
7. New format uses canonical **RGB(A)** sample order, legacy formats keep OpenCV's native **BGR(A)** (needed for byte compatibility).
8. `CMAKE_CXX_EXTENSIONS OFF` (`-std=c++23` instead of `gnu++23`), `CMAKE_POSITION_INDEPENDENT_CODE ON`.
9. All failures exit with code 1 as before (no new exit-code scheme). Verification after embedding is on by default (`-noverify` to skip); output is written to `*.slx-partial.*`, verified, then renamed.
10. `PROJECT_VERSION "888.0.0"`, `#test_dwt.sh`, the obfuscation table (including the invalid UTF-8 entry for `(`) and `input/Readme.md` are untouched.
11. Comments: all existing comments were kept except these, because their blocks were deleted or restructured: `// Explicitly keep the existing alpha value`, `// Reset for next byte`, `// Lowercase the extension check`, `// For transform()`, `//#include "Text_LSB_start-end.h"` and `//(for testing instead of ...)` in `main.cpp`. The first-line comment of `Text_LSB_null.h` ("works somewhat but buggy ...") is now outdated; I left it. New code has no comments.
12. I did not have your `input/*.png` files. All tests use synthetic images; `test_lsb.sh` was run against a synthetic `xubuntu-vivid.png` that I removed again.

## 3. Known limitations and risks

- **Detectability.** The header (`SLX\x01`, fixed place, fixed layout) is a trivial fingerprint. The chi-square scan in `-mode analyze` flags sequential LSB clearly (p = 1.0 over the first 30% of a smooth test image, where the 90 KB payload sat, falling to 0 afterwards). Random and adaptive placement are *not* secure against this attack either at that embedding rate (whole-image p ~ 0 for both); they only change where the changes are. LSB replacement stays detectable by RS / sample-pair analysis in general.
- **Alpha channel.** RGBA carriers also use the alpha LSB. Fully transparent pixels (alpha = 0) are rewritten to alpha = 1 in places, and some tools clear RGB under alpha = 0 on re-save, which would destroy payload bits stored there. OpenCV/libpng keep them, which is what the tests cover.
- **Carrier metadata** (ICC, EXIF, text chunks) is not preserved: OpenCV decodes and re-encodes. Only the pixel data is the carrier.
- **Passphrase on the command line** is visible in `ps` and shell history (`-kf` and `STEGOLYX_PASSPHRASE` exist; argv memory cannot be wiped).
- **Header is plaintext and unauthenticated for unkeyed images** (CRC only). Keyed images authenticate the header as AEAD associated data.
- **Hand-written SipHash-2-4** (`SipHash.h`) is used for the keyed permutation. It matches the published vector, OpenSSL and libsodium on 2000 random inputs, but it is still custom code. Replacing it by libsodium's call costs ~5x speed.
- `random-lsb` on huge carriers is bound by random DRAM writes (12 s at 24 MP / 33 M slots).
- Not tested: aarch64 / big-endian (endianness handling is coded but unexercised), Ubuntu development release, Fedora Rawhide, libFuzzer, scan-build, real-world images.

## 4. Questions that decide the next steps

**Q1 - Compiler baseline.** Is "clang >= 19 or g++ >= 13" acceptable, or must stock clang-18 work? Supporting clang-18 means replacing `std::expected` with a small own `Result` type (about 150 lines) or `tl::expected`, which conflicts with your C++23 preference. *My recommendation:* keep the baseline.

**Q2 - Crypto backend.** Keep libsodium (misuse-resistant API, Argon2id, simplest), or move to OpenSSL (already in your old link list, Ubuntu 24.04 has 3.0 without Argon2, so PBKDF2/scrypt only) or Poco::Crypto (on your preference list; it wraps OpenSSL, and I did not verify AEAD tag support in the Ubuntu 1.11 build)? *My recommendation:* libsodium.

**Q3 - Threat model / goal.** Is the project an educational playground or should it resist detection? That decides:
- *Playground:* keep the self-describing header (good diagnostics), add more analysis tools.
- *Stealth:* header whitening with a key-derived mask, key-derived header position, no magic, embedding-rate limits and a "decoy" mode. Cost: diagnostics get worse (a wrong key looks like noise).

**Q4 - Next embedding algorithms (pick an order).**
1. LSB matching (+-1) - small change, removes the pairs-of-values artifact the chi-square scan sees.
2. Matrix embedding (Hamming / syndrome coding) - fewer changes per bit; needs a capacity/efficiency trade-off setting.
3. Cost-driven adaptive embedding (HUGO / S-UNIWARD style) - the real step up from today's simple complexity map.
4. DCT domain (JPEG carriers) - needs libjpeg(-turbo) coefficient access, OpenCV cannot do it.
5. DWT - your `#test_dwt.sh` suggests this; needs a wavelet implementation (no Ubuntu package I would rely on).
*My recommendation:* 1, then 3, then 4. Do you want JPEG carriers at all?

**Q5 - Carrier fidelity.** Keep OpenCV for I/O, or add a lossless PNG path (libpng / libspng) that preserves ancillary chunks and writes the exact IDAT you choose? Also: should 16-bit carriers use only the low byte (current) or both bytes?

**Q6 - Alpha policy.** Add `-channels rgb|rgba` (default rgb, never touch alpha)? Safer for transparent PNGs, costs 25% capacity. *My recommendation:* default to RGB-only.

**Q7 - Robustness vs. capacity.** Should payloads survive recompression / resizing (social-media style)? That needs error-correcting codes (Reed-Solomon) and a transform-domain embedding (Q4.4/4.5); it is a different feature set from the current lossless-carrier design.

**Q8 - Compression.** Add optional zlib/zstd per entry (compress-then-encrypt)? Image entries are already compressed, text/binary would benefit. Needs one flag bit in the entry header (format version bump or the reserved `flags` byte).

**Q9 - Library or CLI?** Keep `stegolyx_shared` internal, or install it as a library with a CMake package config (and maybe Python bindings for experiments)? Parallelising the adaptive map and permutation (threads) is easy once this is decided.

**Q10 - Legacy policy.** Keep the legacy methods indefinitely, or deprecate them after a release (warning first, removal later)? Should `-d` without `-method` also try the legacy decoders (`legacy-startend` has strong markers; `legacy-null` is a heuristic and would produce false positives on arbitrary images)?

**Q11 - CI and packaging.** Want a GitHub Actions matrix (clang-20, g++-13, g++-14, sanitizers, clang-tidy, CTest), a `.clang-format`, and a Debian/Ubuntu packaging recipe (dependencies are all Ubuntu packages)?

**Q12 - Multi-carrier payloads.** Split one payload across several images (optionally with erasure coding / secret sharing)? The container already has entry framing; this needs a part-index layer.

## 5. Suggested roadmap

| Round | Content | Depends on |
|---|---|---|
| 2a | `-channels` option, LSB matching, benchmark mode (PSNR / chi-square / RS over a directory) | Q4, Q6 |
| 2b | stealth options (header whitening, key-derived position) or richer diagnostics | Q3 |
| 2c | optional compression, clang-format, CI | Q8, Q11 |
| 3 | cost-driven adaptive embedding, matrix embedding | Q4 |
| 4 | JPEG/DCT carriers or lossless PNG chunk preservation | Q4.4, Q5 |
| later | error correction, multi-carrier payloads, library packaging | Q7, Q9, Q12 |

Information I would need to be reliable: a representative set of your real carrier images (formats, sizes, alpha usage), and whether anyone else has to decode the images (that fixes how stable the format must be).
