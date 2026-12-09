# Stegolyx

- Image steganography playground (spatial domain, LSB family) - experimental.
- Binary container with text, image and file entries, CRC protected, optionally encrypted.
- Algorithms: `lsb`, `random-lsb`, `adaptive-lsb`, 1-4 bit planes. Legacy methods are kept alive and fixed: `legacy-null`, `legacy-startend`, `legacy-image`.
- Analysis helpers: capacity report, PSNR/MSE, chi-square scan.
- Testing, experimental....

> Start to end marker apparently works more precise for text extraction, as end null byte appends characters on some images. (Fixed: the null terminator was never written, see `docs/ANALYSIS.md`.)


## Deps
```
- libopencv-dev | https://opencv.org/ | https://github.com/opencv/opencv
- libsodium-dev | https://libsodium.org/ | https://github.com/jedisct1/libsodium
- cmake >= 3.28, clang >= 19 (apt install clang-20) or g++ >= 13
- optional: clang-tidy-20, llvm-20 (symbolizer for sanitizer reports), imagemagick (identify in test_lsb.sh), shellcheck
```

Clang 18 (the Ubuntu 24.04 default) cannot use `std::expected` from libstdc++; configure fails with a message. Use `clang++-20` or `-DUSE_CLANG=OFF` (g++ 13/14).

## Build

- Build OS: "Ubuntu 24.04"

... cmake ...
(g++/clang - Cmakelists "option(USE_CLANG" ON/OFF - default clang)

- ```./build_cmake.sh``` - build, run CTest, run test_lsb.sh
- ```CMAKE_EXTRA_ARGS="-DUSE_CLANG=OFF" ./build_cmake.sh``` - same with g++
- ```./clean_cmake.sh``` - tidy build

Useful options: `-DENABLE_SANITIZERS=OFF`, `-DENABLE_LTO=ON`, `-DENABLE_HARDENING=OFF`, `-DENABLE_CLANG_TIDY=ON`, `-DBUILD_TESTS=OFF`.

## Use

```
bin/stegolyx -h

bin/stegolyx -mode text -i cover.png -t "secret" -o out.png
bin/stegolyx -d -i out.png -o secret.txt
bin/stegolyx -d -i out.png                                  # text to stdout

bin/stegolyx -mode multi -method adaptive-lsb -bits 2 -k "pass" \
             -i cover.png -t "note" -fg hidden.png -f data.bin -o out.png
bin/stegolyx -d -i out.png -o extracted/ -k "pass"          # one file per entry

bin/stegolyx -mode info    -i cover.png                      # capacity per plane count
bin/stegolyx -mode analyze -i out.png -ref cover.png         # PSNR, chi-square scan

bin/stegolyx -mode text -method legacy-startend -i cover.png -t "old format" -o old.png
bin/stegolyx -d -method legacy-startend -i old.png -o old.txt
```

Output must be lossless (png, bmp, tiff); jpg/webp are refused because they destroy the payload. After writing, the file is read back and verified (`-noverify` to skip).

## Tests

`ctest --test-dir build --output-on-failure` runs unit/round-trip/legacy suites and an end-to-end CLI script, all under the sanitizer set of the CMake config.

## Docs

- `docs/FORMAT.md` - container and placement specification
- `docs/ANALYSIS.md` - defects found in the original code
- `followup_note.md` - open questions and the path forward


## Todo

- multi line text (done: new format and legacy-startend)
- image to image (done: image entries keep the original file; legacy-image fixed)
- alternative embedding to LSB only (random and adaptive done; see followup_note.md)
- other alternatives to startend marker / null marker? (length + CRC container)
- beautify code
- sec? (header/format hardening, see followup_note.md)
- alternative obfuscation tables?
- encryption? (done: optional Argon2id + XChaCha20-Poly1305)
