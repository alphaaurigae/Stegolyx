# Analysis of the original code (baseline commit) and what changed

Evidence was produced by compiling the original sources and running them under ASan/UBSan.

## Defects found

| Where | Defect | Evidence / impact | Resolution |
|---|---|---|---|
| `Text_LSB_null.h` | `string termination = "\0";` is an empty string (built from a C string), so the terminator was never written | after the text the original LSBs remained (`hi` + `DA` decoded from a crafted carrier); this is the "random appended characters" bug | terminator written; capacity check includes it |
| `Text_LSB_null.h` | capacity check ignored the terminator; `int` overflow in `w*h*ch` and `size*8` | latent out-of-bounds write once the terminator exists | `size_t` arithmetic, exact-fit tests |
| `Text_LSB_null.h` | `isprint(char)` with negative `char` is UB; decoder silently truncated at the first non-printable byte | multi-line / UTF-8 text lost without any error | explicit 0x20..0x7E check; embedder refuses such text; new format carries any bytes |
| `obv.h` | two definitions of `deobfuscateText`; `runtime_error` without `std::`; non-const, non-inline global map in a header | start-end variant did not compile at all | rewritten, constexpr tables, `static_assert` on size/uniqueness |
| `obv.h` | second decoder reads past the end (`obfuscatedText[i++]` in an inner loop); first decoder never resets on unmapped bytes | UB, and any UTF-8 or newline corrupts the rest of the text | greedy 3-byte matcher, unmapped bytes pass through (multi-line now works) |
| `obv.h` | 54 of 95 table entries are visible glyphs, one (`(` -> `E0 02 09`) is invalid UTF-8 | cosmetic; kept for byte compatibility | unchanged, documented |
| both text headers | identical include guard `TEXT_LSB_H`, `using namespace` in headers | silent exclusion when both are included | distinct guards, namespaces `legacy::null_term`, `legacy::start_end` |
| `Text_LSB_start-end.h` | untrusted 32-bit length drives the decode loop; `embedBit` silently skips unsupported channel counts | wasted work, silent data loss | length validated against remaining capacity before decoding |
| all | `at<Vec3b>` etc. regardless of depth | 16-bit PNGs: bytes addressed as 8-bit, high bytes modified | depth-aware carrier (low byte of 16-bit samples) |
| `Image_LSB.h` | `at<Vec4b>` on 3-channel carriers; smaller foreground read out of bounds | **ASan heap-buffer-overflow** reproduced | channel/size aware, foreground resized |
| `Image_LSB.h` | embeds the foreground's *least* significant bit (noise) | extraction returns noise, not an image | embeds the most significant bit (assumption, see note) |
| `Image_LSB.h` | `extractImageLSB` needs the foreground and loops over the wrong size; never wired into `-d` | placeholder | extraction wired (`-method legacy-image`) |
| `main.cpp` | `IMREAD_COLOR \| IMREAD_UNCHANGED` is `-1` (UNCHANGED) | misleading, flags are not a bitmask here | `IMREAD_UNCHANGED` |
| `main.cpp` | `transform(..., ::tolower)` lower-cases the whole output path | `OUT_Case.PNG` was written as `out_case.png` (reproduced); `::tolower(char)` is UB | only a copy of the extension is lower-cased, with `unsigned char` |
| `main.cpp` | JPEG output | payload destroyed, exit code 0, "Text saved" (reproduced) | lossy/unknown formats refused; read-back verification |
| `main.cpp` | `-h` unsupported although `build_cmake.sh` advertises it; `-d` without `-o` fails; uncaught exceptions abort; `exit(1)` skips destructors | usability / robustness | rewritten CLI, usage text, stdout extraction, single error path |
| `CMakeLists.txt` | `CMAKE_CXX_COMPILER` set after `project()` | the configure step probed `/usr/bin/c++`; `USE_CLANG` worked by accident | compiler chosen before `project()`, ID hack removed |
| `CMakeLists.txt` | links `z ssl crypto boost_*` and every OpenCV module; Boost is against your policy | link failure on a clean Ubuntu | only `core imgcodecs imgproc` + libsodium |
| `CMakeLists.txt` | `${BIN}` undefined; `file(MAKE_DIRECTORY ${BUILD_DIR})` makes `build/build`; `my_clean` removes that wrong dir; names tried oldest first; minimum versions too low for C++23 | various | fixed, newest compiler preferred |
| `CMakeLists.txt` | no hardening, no tests | | hardening flags, LTO and clang-tidy options, CTest |
| `build_cmake.sh` | no fail-fast: tests ran even when the build failed | | `set -euo pipefail`, runs CTest |
| `test_lsb.sh` | never compares decoded text with the input | a broken round trip still "passed" | explicit `cmp`, more methods |
| `.gitignore` | `output/` not ignored | test images could be committed | added |

## Not changed

`#test_dwt.sh` (absolute path of your machine, old binary name, `#` prefix), `LICENSE`, `input/Readme.md`, the obfuscation table.

## Design added in this round

New binary container (`docs/FORMAT.md`) with CRC-protected, multi-entry payloads; algorithms `lsb`, `random-lsb`, `adaptive-lsb`; 1-4 bit planes; optional Argon2id + XChaCha20-Poly1305; 8/16-bit and 1/3/4-channel carriers; capacity report, PSNR/MSE and chi-square analysis modes; read-back verification; path-safe extraction.
