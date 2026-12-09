#!/bin/bash
set -uo pipefail

bin="${1:?usage: test_cli.sh <path-to-stegolyx>}"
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

echo "[new format text roundtrip]"
text=$'first line\nsecond line with "quotes" \\ and $dollar and \xc3\xa4\xc3\xb6\xc3\xbc'
check "embed multi-line text" "$bin" -mode text -method lsb -i "$work/cover.ppm" -t "$text" -o "$work/out.png"
check "extract to file" "$bin" -mode text -method lsb -i "$work/out.png" -o "$work/dec.txt" -d
printf '%s' "$text" > "$work/expected.txt"
check "decoded text identical" cmp "$work/dec.txt" "$work/expected.txt"
"$bin" -d -i "$work/out.png" > "$work/stdout.txt" 2>/dev/null
check "extract to stdout identical" cmp "$work/stdout.txt" "$work/expected.txt"

echo "[output name and format handling]"
check "uppercase output name is preserved" "$bin" -mode text -i "$work/cover.ppm" -t x -o "$work/OUT_Case.PNG"
check "file with uppercase name exists" test -f "$work/OUT_Case.PNG"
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

echo "[legacy methods]"
legacy_text='daremightythings abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789  !"$%&/()=?|><#+*~{[]}-.,_:;'
printf '%s' "$legacy_text" > "$work/legacy_expected.txt"
for method in legacy-null legacy-startend; do
    check "$method embed" "$bin" -mode text -method "$method" -i "$work/cover.ppm" -t "$legacy_text" -o "$work/$method.png"
    check "$method extract" "$bin" -mode text -method "$method" -i "$work/$method.png" -o "$work/$method.txt" -d
    check "$method text identical" cmp "$work/$method.txt" "$work/legacy_expected.txt"
done
check "legacy-null refuses newlines" fails "$bin" -mode text -method legacy-null -i "$work/cover.ppm" -t $'a\nb' -o "$work/ln.png"
check "legacy-startend carries newlines" "$bin" -mode text -method legacy-startend -i "$work/cover.ppm" -t $'a\nb' -o "$work/ls.png"
check "legacy rejects passphrases" fails "$bin" -mode text -method legacy-null -i "$work/cover.ppm" -t x -k pw -o "$work/lk.png"
check "legacy-image embed" "$bin" -mode image -method legacy-image -i "$work/cover.ppm" -fg "$work/fg.ppm" -o "$work/li.png"
check "legacy-image extract" "$bin" -mode image -method legacy-image -i "$work/li.png" -o "$work/li_out.png" -d
check "plain image gives a legacy hint" bash -c "'$bin' -d -i '$work/cover.ppm' -o '$work/none.txt' 2>&1 | grep -q legacy"

echo "[analysis]"
check "analyze with reference" "$bin" -mode analyze -i "$work/out.png" -ref "$work/cover.ppm"
check "analyze without reference" "$bin" -mode analyze -i "$work/out.png"

check "no partial files are left behind" bash -c "! ls '$work'/*.slx-partial* '$work'/*/*.slx-partial* 2>/dev/null | grep -q ."

echo
echo "$checks checks, $failures failed"
[ "$failures" -eq 0 ]
