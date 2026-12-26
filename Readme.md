# Stegolyx

Experimental image steganography toolkit for spatial-domain image steganography using least-significant-bit (LSB) embedding.

## Dependencies

- OpenCV
- libsodium

## Build

```bash
./build_cmake.sh
CMAKE_EXTRA_ARGS="-DUSE_CLANG=OFF" ./build_cmake.sh
./clean_cmake.sh
```

`build_cmake.sh` configures and builds the project, runs CTest, and then runs `test_lsb.sh` as an additional command-line smoke test.

## Usage

```text
stegolyx -mode text|image|binary|multi -method <method> -i <cover> -o <out.png> [entries] [options]
stegolyx -d -i <stego> [-o <file|dir>] [-method <method>] [-k <passphrase>]
stegolyx -mode info -i <image>
stegolyx -mode analyze -i <stego> [-ref <cover>]
```

### Methods

| Method | Description |
|---|---|
| `lsb` | Sequential LSB placement using the SLX1 binary container (default). |
| `random-lsb` | Keyed pseudo-random LSB placement; requires `-k` or `-kf`. |
| `adaptive-lsb` | LSB placement restricted to sufficiently textured samples. |
| `legacy-null` | Legacy null-terminated printable-ASCII text format. |
| `legacy-startend` | Legacy start/end framed text format using the Unicode obfuscation table. |
| `legacy-image` | Legacy one-bit image-in-image format. |

Entries can be supplied repeatedly and retain their order: `-t <text>`, `-tf <file>`, `-fg <image>`, and `-f <file>`. Image entries retain their original encoded file bytes.

Options include `-bits <1..4>`, `-k <passphrase>`, `-kf <file>`, `-kdf <interactive|moderate|sensitive>`, `-ref <image>`, `-force`, `-noverify`, `-v`, and `-h`.

Output formats must preserve the image exactly: `png` and `tiff` support 8-bit and 16-bit gray, colour and alpha images; `bmp` supports 8-bit gray or colour; `ppm`/`pgm`/`pnm` support their matching 8-bit or 16-bit gray or colour images; `pbm` is accepted only for binary 8-bit grayscale. Lossy formats (`jpg`, `webp`) and depth or channel conversions are refused. Written payloads are read back and verified by default; `-noverify` disables verification.

Directory extraction creates new files with owner-only permissions (`0600`). Replacing an existing regular file with `-force` preserves its permission bits.

## Text and Unicode

The SLX1 container stores text entry data as bytes. The `lsb`, `adaptive-lsb`, and `random-lsb` algorithms preserve those bytes without transliteration, Unicode normalization, or use of the obfuscation table. UTF-8 text—including multilingual text, punctuation, and control whitespace—is supported and preserved byte-for-byte.

`src/shared/obv.h` defines a 192-entry mapping keyed by Unicode code point (`char32_t`). It is used by the retained `legacy-startend` path, not by the current SLX1 container algorithms. The mapping covers printable ASCII, tab, line feed, carriage return, and selected currency, typographical, and mathematical symbols. Unmapped Unicode code points pass through unchanged; this includes many letters used in European languages, such as `ä`, `ö`, `ü`, `ß`, and `é`. Encoded values are four-byte UTF-8 sequences in the Unicode tag-block range U+E0020–U+E00DF. Applications may strip or alter default-ignorable characters, so this representation is not guaranteed to survive arbitrary text sanitizers or transports.

The 192-entry mapping replaces the earlier mapping. `legacy-startend` data encoded with an earlier mapping is not backward-compatible with the current table.

## Tests

```bash
ctest --test-dir build --output-on-failure
./test_lsb.sh
```

CTest registers `core`, `roundtrip`, `obfuscation`, and `cli`. The round-trip tests cover all three current SLX1 embedding algorithms. The obfuscation tests validate mapping uniqueness, UTF-8 validity, mapped round-trips, and preservation of unmapped or malformed input bytes. `test_lsb.sh` is a separate smoke test and still exercises the retained legacy CLI methods.

## Documentation

- `docs/FORMAT.md` — SLX1 container, placement algorithms, text byte handling, and legacy formats.
- `docs/ANALYSIS.md` — historical defect analysis and current implementation status.
