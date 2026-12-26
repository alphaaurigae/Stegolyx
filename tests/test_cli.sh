#!/bin/bash
set -uo pipefail

bin="${1:?usage: test_cli.sh <path-to-stegolyx>}"
repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

failures=0
checks=0

check() {
    local description="$1"
    shift
    checks=$((checks + 1))
    if "$@" >/dev/null 2>&1; then
        echo "  ok   $description"
    else
        echo "  FAIL $description"
        failures=$((failures + 1))
    fi
}

check_diagnostic() {
    local description="$1"
    shift
    checks=$((checks + 1))
    local log="$work/diagnostic.log"
    if "$@" >"$log" 2>&1; then
        echo "  ok   $description"
    else
        echo "  FAIL $description"
        cat "$log"
        failures=$((failures + 1))
    fi
}

capture_stdout() {
    local output="$1"
    shift
    "$@" > "$output" 2>/dev/null
}

fails() {
    ! "$@"
}

make_ppm() {
    local file="$1" width="$2" height="$3"
    { printf 'P6\n%d %d\n255\n' "$width" "$height"; head -c $((width * height * 3)) /dev/urandom; } > "$file"
}

make_ppm "$work/cover.ppm" 160 120
make_ppm "$work/small.ppm" 12 12
make_ppm "$work/fg.ppm" 24 24
make_ppm "$work/inner_cover.ppm" 24 24

echo "[help and usage]"
check "-h exits 0" "$bin" -h
check "-h prints usage" bash -c "'$bin' -h 2>&1 | grep -q Usage"
check "no arguments exits 1" fails "$bin"
check "unknown argument exits 1" fails "$bin" -bogus
check "missing input exits 1" fails "$bin" -mode text -t x -o "$work/o.png"

echo "[new format Unicode text roundtrip]"
text=$'first line\nsecond line with "quotes" \\ and $dollar\nGerman: ä ö ü Ä Ö Ü ß ẞ\nFrench: à â æ ç é è ê ë î ï ô œ ù û ü ÿ\nEuropean: á í ó ú ñ ý č ć š ž ř ů ű ő ł ą ę đ ð þ\nTypography: € £ ¥ © ® ™ ° § ¹ ² ´ … — « »\tTab\rCarriage return'
printf '%s' "$text" > "$work/expected.txt"
for method in lsb adaptive-lsb random-lsb; do
    key_args=()
    if [[ "$method" == "random-lsb" ]]; then
        key_args=(-k "unicode roundtrip key")
    fi
    check "$method embeds Unicode text" "$bin" -mode text -method "$method" -i "$work/cover.ppm" -t "$text" "${key_args[@]}" -o "$work/$method-unicode.png"
    check "$method extracts Unicode text" "$bin" -d -i "$work/$method-unicode.png" -o "$work/$method-unicode.txt" "${key_args[@]}"
    check "$method preserves exact UTF-8 bytes" cmp "$work/$method-unicode.txt" "$work/expected.txt"
    check "$method stdout extraction succeeds" capture_stdout "$work/$method-unicode-stdout.txt" "$bin" -d -i "$work/$method-unicode.png" "${key_args[@]}"
    check "$method stdout extraction preserves exact UTF-8 bytes" cmp "$work/$method-unicode-stdout.txt" "$work/expected.txt"
done

echo "[output name and format handling]"
check "uppercase output name is preserved" "$bin" -mode text -i "$work/cover.ppm" -t x -o "$work/OUT_Case.PNG"
check "file with uppercase name exists" test -f "$work/OUT_Case.PNG"
check "create output for permission-preservation test" "$bin" -mode text -i "$work/cover.ppm" -t x -o "$work/restricted.png"
chmod 600 "$work/restricted.png"
check "overwrite preserves existing output permissions" "$bin" -mode text -i "$work/cover.ppm" -t y -o "$work/restricted.png"
check "restricted output mode remains unchanged" test "$(stat -c '%a' "$work/restricted.png")" = 600
check "jpg output is refused" fails "$bin" -mode text -i "$work/cover.ppm" -t x -o "$work/o.jpg"
check "no jpg file was written" test ! -e "$work/o.jpg"
check "missing extension is refused" fails "$bin" -mode text -i "$work/cover.ppm" -t x -o "$work/noext"

echo "[capacity]"
check "too much text for a tiny cover is refused" fails "$bin" -mode text -i "$work/small.ppm" -t "$(head -c 400 /dev/zero | tr '\0' a)" -o "$work/tiny.png"
check "no output file after a refused embed" test ! -e "$work/tiny.png"
check "info mode works" "$bin" -mode info -i "$work/cover.ppm"
check "info lists capacities" bash -c "'$bin' -mode info -i '$work/cover.ppm' 2>&1 | grep -q 'planes 4'"
head -c 4000 /dev/urandom > "$work/blob.bin"
check "4000 bytes do not fit at 1 bit on a 12x12 cover" fails "$bin" -mode binary -i "$work/small.ppm" -f "$work/blob.bin" -o "$work/b1.png"
head -c 4000 /dev/urandom > "$work/blob2.bin"
check "4000 bytes fit at 2 bits on the large cover" "$bin" -mode binary -i "$work/cover.ppm" -f "$work/blob2.bin" -bits 2 -o "$work/b2.png"
check "binary extract" "$bin" -d -i "$work/b2.png" -o "$work/blob2.out"
check "binary identical" cmp "$work/blob2.bin" "$work/blob2.out"

echo "[keys]"
check "keyed embed (adaptive)" "$bin" -mode text -method adaptive-lsb -i "$work/cover.ppm" -t "secret" -k "pass phrase" -o "$work/keyed.png"
check "keyed extract with passphrase" "$bin" -d -i "$work/keyed.png" -o "$work/keyed.txt" -k "pass phrase"
printf 'secret' > "$work/keyed_expected.txt"
check "keyed text identical" cmp "$work/keyed.txt" "$work/keyed_expected.txt"
check "keyed extract without passphrase fails" fails "$bin" -d -i "$work/keyed.png" -o "$work/nokey.txt"
check "keyed extract with wrong passphrase fails" fails "$bin" -d -i "$work/keyed.png" -o "$work/wrongkey.txt" -k "pass phrasE"
printf 'pass phrase\n' > "$work/key.txt"
check "passphrase from key file" "$bin" -d -i "$work/keyed.png" -o "$work/keyfile.txt" -kf "$work/key.txt"
check "passphrase from environment" env STEGOLYX_PASSPHRASE="pass phrase" "$bin" -d -i "$work/keyed.png" -o "$work/envkey.txt"
check "random-lsb without passphrase fails" fails "$bin" -mode text -method random-lsb -i "$work/cover.ppm" -t x -o "$work/r.png"
check "random-lsb with passphrase" "$bin" -mode text -method random-lsb -i "$work/cover.ppm" -t "scattered" -k pw -o "$work/r.png"
check "random-lsb extract" "$bin" -d -i "$work/r.png" -o "$work/r.txt" -k pw

check "empty -k is refused" fails "$bin" -mode text -i "$work/cover.ppm" -t secret -k "" -o "$work/emptykey.png"
check "no output after empty -k" test ! -e "$work/emptykey.png"
check "unkeyed payload plus passphrase warns" bash -c "'$bin' -d -i '$work/b2.png' -o '$work/warned.out' -k pw 2>&1 | grep -q Warning"
check "keyed payload does not warn" bash -c "! '$bin' -d -i '$work/keyed.png' -o '$work/quiet.out' -k 'pass phrase' 2>&1 | grep -q Warning"

echo "[multiple entries, nesting and directory extraction]"
"$bin" -mode text -i "$work/inner_cover.ppm" -t inner -o "$work/inner.png" >/dev/null 2>&1
printf 'notes' > "$work/notes.txt"
check "multi embed (text, text file, image, binary)" "$bin" -mode multi -i "$work/cover.ppm" -t "plain text" -tf "$work/notes.txt" -fg "$work/inner.png" -f "$work/blob.bin" -bits 4 -o "$work/multi.png"
check "multi extract into directory" "$bin" -d -i "$work/multi.png" -o "$work/multi_out"
check "text entry written" test -f "$work/multi_out/entry0.txt"
check "text file entry keeps its name" cmp "$work/multi_out/notes.txt" "$work/notes.txt"
check "image entry is byte identical" cmp "$work/multi_out/inner.png" "$work/inner.png"
check "binary entry is byte identical" cmp "$work/multi_out/blob.bin" "$work/blob.bin"
check "second extraction refuses to overwrite" fails "$bin" -d -i "$work/multi.png" -o "$work/multi_out"
check "-force overwrites" "$bin" -d -i "$work/multi.png" -o "$work/multi_out" -force
check "nested image still carries its own payload" "$bin" -d -i "$work/multi_out/inner.png" -o "$work/nested.txt"
printf 'inner' > "$work/nested_expected.txt"
check "nested payload identical" cmp "$work/nested.txt" "$work/nested_expected.txt"
check "image entry that is not an image is refused" fails "$bin" -mode image -i "$work/cover.ppm" -fg "$work/notes.txt" -o "$work/bad.png"

echo "[untrusted entry names]"
mkdir -p "$work/c1" "$work/c2" "$work/linked"
printf 'FIRST' > "$work/c1/a_2.txt"
printf 'SECOND' > "$work/c1/a.txt"
printf 'THIRD' > "$work/c2/a.txt"
check "embed colliding names" "$bin" -mode binary -i "$work/cover.ppm" -f "$work/c1/a_2.txt" -f "$work/c1/a.txt" -f "$work/c2/a.txt" -o "$work/collide.png"
check "extract colliding names with -force" "$bin" -d -i "$work/collide.png" -o "$work/collide_out" -force
check "first colliding entry survives" cmp "$work/collide_out/a_2.txt" "$work/c1/a_2.txt"
check "third colliding entry gets a unique name" cmp "$work/collide_out/a_2_1.txt" "$work/c2/a.txt"
printf 'KEEP' > "$work/keep.txt"
ln -s ../keep.txt "$work/linked/a.txt"
check "-force refuses to follow a symlink" fails "$bin" -d -i "$work/collide.png" -o "$work/linked" -force
check "symlink target is untouched" test "$(cat "$work/keep.txt")" = "KEEP"

echo "[input and output streams]"
check "passphrase from a pipe" bash -c "'$bin' -d -i '$work/keyed.png' -o '$work/piped.txt' -kf <(printf 'pass phrase')"
check "directory as input is refused" fails "$bin" -mode binary -i "$work/cover.ppm" -f "$work" -o "$work/dir.png"
check_diagnostic "directory as input reports cleanly" bash -c "'$bin' -mode binary -i '$work/cover.ppm' -f '$work' -o '$work/dir.png' 2>&1 | grep -q 'is a directory'"
check "stdout write failure in extraction mode" fails bash -c "'$bin' -d -i '$work/keyed.png' -k 'pass phrase' > /dev/full"
check "stdout write failure in info mode" fails bash -c "'$bin' -mode info -i '$work/cover.ppm' > /dev/full"
check "stdout write failure in analyze mode" fails bash -c "'$bin' -mode analyze -i '$work/cover.ppm' > /dev/full"
: > "$work/empty.bin"
check_diagnostic "empty image entry reports cleanly" bash -c "'$bin' -mode image -i '$work/cover.ppm' -fg '$work/empty.bin' -o '$work/e.png' 2>&1 | grep -q 'not a decodable image'"

echo "[legacy reversibility]"
flag=$'\xf0\x9f\x8f\xb4\xf3\xa0\x81\xa7\xf3\xa0\x81\xa2\xf3\xa0\x81\xbf'
check "legacy-startend refuses text it cannot restore" fails "$bin" -mode text -method legacy-startend -i "$work/cover.ppm" -t "$flag" -noverify -o "$work/flag.png"
check "nothing written for irreversible text" test ! -e "$work/flag.png"

echo "[analysis]"
analysis_cover="$repo_root/input/1010maverick.png"
check_diagnostic "analysis fixture embeds from input/1010maverick.png" "$bin" -mode text -method lsb -i "$analysis_cover" -t "analysis fixture" -o "$work/analysis-stego.png"
check_diagnostic "analyze with reference" "$bin" -mode analyze -i "$work/analysis-stego.png" -ref "$analysis_cover"
check_diagnostic "analyze without reference" "$bin" -mode analyze -i "$work/analysis-stego.png"

printf 'untouched' > "$work/victim.txt"
ln -s victim.txt "$work/planted.slx-partial.png"
check "embed next to a planted symlink succeeds" "$bin" -mode text -i "$work/cover.ppm" -t x -o "$work/planted.png"
check "planted symlink target is untouched" test "$(cat "$work/victim.txt")" = "untouched"
check "output is a regular file" bash -c "test -f '$work/planted.png' && test ! -L '$work/planted.png'"
rm -f -- "$work/planted.slx-partial.png"

check "no partial files are left behind" bash -c "! find '$work' \( -name '*slx-partial*' -o -name '.slx-extract.*' \) | grep -q ."

echo
echo "$checks checks, $failures failed"
[ "$failures" -eq 0 ]
