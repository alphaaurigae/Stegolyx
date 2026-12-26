# Analysis of the original code and current implementation

The historical defects below were identified by compiling the baseline sources and running them under ASan/UBSan. The resolution column describes the resulting implementation, including the Unicode obfuscation changes and current test layout.

## Historical defects and resolutions

| Area | Historical defect | Impact | Current resolution / status |
|---|---|---|---|
| `Text_LSB_null.h` | The null terminator was constructed from `"\0"`, producing an empty string; capacity checks also excluded the terminator. | Extracted text could include trailing carrier data, and a corrected terminator could overrun the carrier. | The retained `legacy-null` implementation writes an explicit zero byte and accounts for it in capacity checks. It remains limited to printable ASCII. |
| `Text_LSB_null.h` | `isprint(char)` could receive a negative `char`, and extraction stopped at non-printable bytes. | Undefined behavior and loss of multiline or UTF-8 input. | The legacy method explicitly accepts printable ASCII only. The current SLX1 container algorithms carry text as bytes and preserve UTF-8 input without this restriction. |
| `obv.h` | Duplicate decoder definitions, non-inline global state, and an unsafe decoder that could read beyond the input. | Compilation failures, undefined behavior, and corruption when unmapped bytes occurred. | Replaced by `constexpr` mapping tables, `char32_t` keys, UTF-8 code-point decoding, variable-length UTF-8 handling, and compile-time uniqueness checks. |
| `obv.h` | The original 95-entry table contained visible symbols and one invalid UTF-8 sequence. | Encoded content was not consistently invisible, and one mapping was malformed UTF-8. | Replaced with 192 unique mappings. Each mapped value is a valid four-byte UTF-8 sequence in U+E0020–U+E00DF. The mapping covers printable ASCII, tab, LF, CR, and selected currency, typographical, and mathematical symbols. |
| `obv.h` | Byte-oriented keys could not represent Unicode code points. | Non-ASCII characters could not be looked up as individual Unicode characters. | Mapping keys are `char32_t`. Valid UTF-8 is decoded to code points; unmapped code points and malformed input bytes pass through unchanged. |
| `obv.h` | The old encoded values and decoder assumed three-byte sequences. | Four-byte mappings could not be decoded correctly. | Forward and reverse lookups compare complete UTF-8 sequences; encoded mapping values are validated as four bytes and checked for uniqueness. |
| Both legacy text headers | Identical include guards and namespace pollution from header-level `using namespace` declarations. | Including both headers could silently exclude one implementation. | Distinct include guards and dedicated `legacy::null_term` and `legacy::start_end` namespaces. |
| `Text_LSB_start-end.h` | An untrusted 32-bit length controlled extraction before validation. | Excessive work or invalid reads on malformed frames. | The decoded length is checked against the remaining carrier capacity before payload extraction. |
| Carrier access | Pixel access assumed 8-bit channel types. | 16-bit PNG carriers could be addressed incorrectly. | The shared carrier abstraction handles supported 8/16-bit and 1/3/4-channel inputs; 16-bit samples are modified through their low byte. |
| `Image_LSB.h` | Channel and foreground-size assumptions could cause out-of-bounds access; the foreground's least significant bit was embedded. | Buffer overflows and noisy extracted images. | The retained legacy image path normalizes channel/depth handling, resizes the foreground, and embeds its most significant bit. |
| CLI image loading and output | Incorrect image read flags, lower-casing the full output path, and accepting lossy output formats. | Incorrect path changes or payload destruction. | Image loading uses explicit supported modes, only the output extension is normalized, lossy formats are refused, and output is read back for verification by default. |
| CLI error handling | Missing help behavior, output assumptions, and uncaught error paths. | Poor usability and abrupt termination. | The CLI provides usage output, stdout extraction, and centralized error handling. |
| `CMakeLists.txt` | Compiler selection, dependency linkage, output directories, and build/test setup were inconsistent. | Fragile clean builds and excessive dependencies. | Compiler selection occurs before project configuration; OpenCV components and libsodium are selected explicitly; hardening, optional sanitizers, and CTest targets are configured. |
| `build_cmake.sh` | The script did not stop after build failures. | Tests could run against stale or missing binaries. | `set -euo pipefail` stops the script on failed commands; the script runs CTest and the additional `test_lsb.sh` smoke test. |
| `test_lsb.sh` | Decoded text was not compared with the source input. | A broken round-trip could be reported as successful. | The smoke test compares input and extracted output bytes. |
| `.gitignore` | Generated output was not ignored. | Test artifacts could be committed accidentally. | Generated `output/` content is ignored. |
| `#test_dwt.sh` | The script used a machine-specific absolute path, an obsolete executable name, and a DWT directory despite not implementing a DWT test. | It was not portable or part of the current test workflow. | Removed as obsolete. It was not registered with CMake or invoked by the build scripts. |

## Current test layout

CTest registers four suites:

- `core`: core unit tests.
- `roundtrip`: container and embedding round-trips, including UTF-8 text through `lsb`, `adaptive-lsb`, and `random-lsb`.
- `obfuscation`: mapping coverage, UTF-8 validity, key/value uniqueness, round-trip behavior, and preservation of unmapped or malformed input.
- `cli`: command-line integration tests, including multilingual text round-trips for all three current container algorithms.

`test_lsb.sh` is an additional smoke test run by `build_cmake.sh`. It still exercises the retained legacy CLI methods. The standalone legacy CTest target and `tests/test_legacy.cpp` have been removed; the production legacy methods have not been removed.

## Current design

The SLX1 container supports multiple text, image, and binary entries with CRC-32 validation. The current embedding algorithms are `lsb`, `random-lsb`, and `adaptive-lsb`, with 1–4 bit planes. Optional encryption uses Argon2id and XChaCha20-Poly1305. Supported carriers include 8/16-bit and 1/3/4-channel images. The CLI provides capacity reporting, PSNR/MSE and chi-square analysis, read-back verification, and path-safe extraction.

Text in SLX1 entries is stored and extracted as bytes. UTF-8 is preserved byte-for-byte; the SLX1 algorithms do not apply the obfuscation mapping. The 192-entry Unicode obfuscation map is used only by the retained `legacy-startend` path. Its new mapping is not compatible with payloads produced using the earlier three-byte mapping.
