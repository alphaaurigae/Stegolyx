# Stegolyx

Experimental image steganography toolkit (spatial domain, LSB).

## Dependencies

- OpenCV
- libsodium

## Build

```bash
./build_cmake.sh
CMAKE_EXTRA_ARGS="-DUSE_CLANG=OFF" ./build_cmake.sh
./clean_cmake.sh
```

## Usage

```cpp
cli.cpp
    "Usage:\n"
    "  [ENCRYPT]"
    "  stegolyx -mode text|image|binary|multi -method <method> -i <cover> -o <out.png> [entries] [options]\n"
    "  [DECRYPT]"
    "  stegolyx -d -i <stego> [-o <file|dir>] [-method <method>] [-k <passphrase>]\n"
    "  stegolyx -mode info -i <image>\n"
    "  stegolyx -mode analyze -i <stego> [-ref <cover>]\n"
    "\n"
    "Methods:\n"
    "  lsb (default)    sequential LSB, binary container\n"
    "  random-lsb       keyed pseudo-random LSB positions (needs -k / -kf)\n"
    "  adaptive-lsb     LSB only in textured regions\n"
    "  legacy-null      old null-terminated printable ASCII text\n"
    "  legacy-startend  old start/end marker text with obfuscation table\n"
    "  legacy-image     old image-in-image 1-bit placeholder\n"
    "\n"
    "Entries (repeatable, order preserved):\n"
    "  -t <text>        text entry\n"
    "  -tf <file>       text entry from file\n"
    "  -fg <image>      image entry (original encoded file bytes are kept)\n"
    "  -f <file>        binary entry\n"
    "\n"
    "Options:\n"
    "  -bits <1..4>     LSB planes per sample (default 1)\n"
    "  -k <pass>        passphrase (enables authenticated encryption)\n"
    "  -kf <file>       read passphrase from file (STEGOLYX_PASSPHRASE env is also honoured)\n"
    "  -kdf <level>     interactive (default) | moderate | sensitive\n"
    "  -ref <image>     cover image for -mode analyze\n"
    "  -force           overwrite existing files when extracting into a directory\n"
    "  -noverify        skip the read-back verification after embedding\n"
    "  -v               verbose report\n"
    "  -h, -help        this help\n";

```

Output formats must be lossless (`png`, `bmp`, `tiff`). Lossy formats (`jpg`, `webp`) are refused. Written payloads are read back and verified by default; `-noverify` disables verification.

## Tests

```bash
ctest --test-dir build --output-on-failure
```

Runs core unit tests, Unicode obfuscation tests, round-trip tests for all current embedding algorithms, and CLI integration tests.

## Documentation

- `docs/FORMAT.md` — container format and placement.
- `docs/ANALYSIS.md` — analysis of original implementation defects.