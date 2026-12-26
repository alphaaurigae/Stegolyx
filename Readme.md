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

```
Stegolyx/build
    Start 1: core
1/4 Test #1: core .............................   Passed    0.51 sec
    Start 2: roundtrip
2/4 Test #2: roundtrip ........................   Passed    6.53 sec
    Start 3: obfuscation
3/4 Test #3: obfuscation ......................   Passed    0.20 sec
    Start 4: cli
4/4 Test #4: cli ..............................   Passed   17.50 sec

100% tests passed, 0 tests failed out of 4

Total Test time (real) =  24.75 sec
identify input background image
Image:
  Filename: input/xubuntu-vivid.png
  Permissions: rw-rw-r--
  Format: PNG (Portable Network Graphics)
  Mime type: image/png
  Class: DirectClass
  Geometry: 2560x1600+0+0
  Units: Undefined
  Colorspace: sRGB
  Type: TrueColor
  Endianness: Undefined
  Depth: 8-bit
  Channels: 3.0
  Channel depth:
    Red: 8-bit
    Green: 8-bit
    Blue: 8-bit
  Channel statistics:
    Pixels: 4096000
    Red:
      min: 0  (0)
      max: 73 (0.286275)
      mean: 4.43197 (0.0173803)
      median: 0 (0)
      standard deviation: 7.77558 (0.0304925)
      kurtosis: 2.08208
      skewness: 1.68795
      entropy: 0.395497
    Green:
      min: 54  (0.211765)
      max: 173 (0.678431)
      mean: 102.975 (0.403825)
      median: 100 (0.392157)
      standard deviation: 22.7808 (0.0893366)
      kurtosis: -0.172833
      skewness: 0.509265
      entropy: 0.938053
    Blue:
      min: 97  (0.380392)
      max: 246 (0.964706)
      mean: 163.402 (0.640791)
      median: 160 (0.627451)
      standard deviation: 29.6463 (0.11626)
      kurtosis: -0.477023
      skewness: 0.342473
      entropy: 0.950872
  Image statistics:
    Overall:
      min: 0  (0)
      max: 246 (0.964706)
      mean: 90.2697 (0.353999)
      median: 86.6667 (0.339869)
      standard deviation: 20.0676 (0.0786963)
      kurtosis: 0.47741
      skewness: 0.846562
      entropy: 0.761474
  Rendering intent: Perceptual
  Gamma: 0.454545
  Chromaticity:
    red primary: (0.64,0.33,0.03)
    green primary: (0.3,0.6,0.1)
    blue primary: (0.15,0.06,0.79)
    white point: (0.3127,0.329,0.3583)
  Matte color: grey74
  Background color: white
  Border color: srgb(223,223,223)
  Transparent color: black
  Interlace: None
  Intensity: Undefined
  Compose: Over
  Page geometry: 2560x1600+0+0
  Dispose: Undefined
  Iterations: 0
  Compression: Zip
  Orientation: Undefined
  Properties:
    date:create: 2026-12-09T09:57:20+00:00
    date:modify: 2025-01-06T20:31:08+00:00
    date:timestamp: 2026-12-26T18:49:21+00:00
    png:IHDR.bit-depth-orig: 8
    png:IHDR.bit_depth: 8
    png:IHDR.color-type-orig: 2
    png:IHDR.color_type: 2 (Truecolor)
    png:IHDR.interlace_method: 0 (Not interlaced)
    png:IHDR.width,height: 2560, 1600
    signature: 4f2acbb2a03b59c9202e167d487a96d08eefc8ac32a57b08f98faacfa2b05b8c
  Artifacts:
    verbose: true
  Tainted: False
  Filesize: 470343B
  Number pixels: 4.096M
  Pixel cache type: Memory
  Pixels per second: 100.76MP
  User time: 0.040u
  Elapsed time: 0:01.040
  Version: ImageMagick 7.1.2-18 Q16 x86_64 23822 https://imagemagick.org
Embedding text into image...

bin/stegolyx -mode text -method lsb -i input/xubuntu-vivid.png -t daremightythings abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 \!"$%&/()=?`|><#+'*~{[]}-.,_:; -o output/lsb/output_textsecret.png

Embedded 1 entry (130 bytes) into output/lsb/output_textsecret.png using lsb (planes=1, unencrypted)


Extracting text from image...

bin/stegolyx -mode text -method lsb -i output/lsb/output_textsecret.png -o output/lsb/decoded_text.txt -d 

Text saved to output/lsb/decoded_text.txt


OK: lsb roundtrip
Embedded 1 entry (130 bytes) into output/lsb/random-lsb.png using random-lsb (planes=1, encrypted)
Text saved to output/lsb/random-lsb.txt
OK: random-lsb roundtrip
Embedded 1 entry (130 bytes) into output/lsb/adaptive-lsb.png using adaptive-lsb (planes=1, unencrypted)
Text saved to output/lsb/adaptive-lsb.txt
OK: adaptive-lsb roundtrip
Embedded into output/lsb/legacy-null.png using legacy-null
Text saved to output/lsb/legacy-null.txt
OK: legacy-null roundtrip
Embedded into output/lsb/legacy-startend.png using legacy-startend
Text saved to output/lsb/legacy-startend.txt
OK: legacy-startend roundtrip

```

