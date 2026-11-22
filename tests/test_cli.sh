#!/bin/sh -eu

program=$1
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' 0

printf '%% comment\n@article{x,\n  title = {A %% value},\n}\n\000' \
    > "$tmpdir/input.bib"

cat > "$tmpdir/expected.bib" <<'EOF'
% comment
@article{x,
  title               = {A \% value},
}
EOF
printf '\000' >> "$tmpdir/expected.bib"

"$program" "$tmpdir/input.bib" > "$tmpdir/stdout.bib"
cmp "$tmpdir/expected.bib" "$tmpdir/stdout.bib"

"$program" -o "$tmpdir/output.bib" "$tmpdir/input.bib"
cmp "$tmpdir/expected.bib" "$tmpdir/output.bib"

"$program" --output "$tmpdir/output2.bib" -- "$tmpdir/input.bib"
cmp "$tmpdir/expected.bib" "$tmpdir/output2.bib"

cp "$tmpdir/input.bib" "$tmpdir/in-place.bib"
"$program" -i "$tmpdir/in-place.bib" > "$tmpdir/in-place.stdout"
cmp "$tmpdir/expected.bib" "$tmpdir/in-place.bib"
if [ -s "$tmpdir/in-place.stdout" ]; then
    echo 'In-place formatting produced output on stdout' >&2
    exit 1
fi

: > "$tmpdir/empty.bib"
"$program" "$tmpdir/empty.bib" > "$tmpdir/empty-output.bib"
cmp "$tmpdir/empty.bib" "$tmpdir/empty-output.bib"

"$program" --help > "$tmpdir/help.txt"
grep -q 'Usage: bibformat' "$tmpdir/help.txt"

if "$program" > /dev/null 2>&1; then
    echo 'Missing input was accepted' >&2
    exit 1
fi
if "$program" --unknown "$tmpdir/input.bib" > /dev/null 2>&1; then
    echo 'Unknown option was accepted' >&2
    exit 1
fi
if "$program" -o > /dev/null 2>&1; then
    echo 'Missing output was accepted' >&2
    exit 1
fi
if "$program" -i -o "$tmpdir/output.bib" "$tmpdir/input.bib" \
        > /dev/null 2>&1; then
    echo 'In-place formatting was combined with an output file' >&2
    exit 1
fi
if "$program" "$tmpdir/input.bib" "$tmpdir/empty.bib" \
        > /dev/null 2>&1; then
    echo 'Multiple inputs were accepted' >&2
    exit 1
fi
if "$program" "$tmpdir/missing.bib" > /dev/null 2>&1; then
    echo 'Missing file was accepted' >&2
    exit 1
fi
if "$program" -o "$tmpdir/input.bib" "$tmpdir/input.bib" \
        > /dev/null 2>&1; then
    echo 'Output overwrote the input' >&2
    exit 1
fi

ln "$tmpdir/input.bib" "$tmpdir/hardlink.bib"
if "$program" -o "$tmpdir/hardlink.bib" "$tmpdir/input.bib" \
        > /dev/null 2>&1; then
    echo 'Output overwrote a hard link to the input' >&2
    exit 1
fi

ln -s "$tmpdir/input.bib" "$tmpdir/symlink.bib"
if "$program" -o "$tmpdir/symlink.bib" "$tmpdir/input.bib" \
        > /dev/null 2>&1; then
    echo 'Output overwrote a symbolic link to the input' >&2
    exit 1
fi


printf '@article{invalid, title = {Unclosed}\n' > "$tmpdir/invalid.bib"
cp "$tmpdir/invalid.bib" "$tmpdir/invalid.original"
if "$program" -i "$tmpdir/invalid.bib" > /dev/null 2>&1; then
    echo 'Unclosed entry was accepted for in-place formatting' >&2
    exit 1
fi
cmp "$tmpdir/invalid.original" "$tmpdir/invalid.bib"
if "$program" -o "$tmpdir/invalid-output.bib" "$tmpdir/invalid.bib" \
        > "$tmpdir/invalid.stdout" 2> "$tmpdir/invalid.stderr"; then
    echo 'Unclosed entry was accepted' >&2
    exit 1
fi
if [ -e "$tmpdir/invalid-output.bib" ]; then
    echo 'Unclosed entry produced an output file' >&2
    exit 1
fi
grep -q 'Unterminated BibTeX entry' "$tmpdir/invalid.stderr"
if [ -s "$tmpdir/invalid.stdout" ]; then
    echo 'Unclosed entry produced output on stdout' >&2
    exit 1
fi

for input in tests/fixtures/parse_invalid_*.bib; do
    name=$(basename "$input")
    diagnostic="$input.stderr.expected"
    output="$tmpdir/$name.out"
    if "$program" -o "$output" "$input" > "$tmpdir/stdout" \
            2> "$tmpdir/stderr"; then
        echo "Invalid fixture accepted: $name" >&2
        exit 1
    fi
    if [ -e "$output" ] || [ -s "$tmpdir/stdout" ]; then
        echo "Invalid fixture wrote output: $name" >&2
        exit 1
    fi
    if ! grep -Fq "$(cat "$diagnostic")" "$tmpdir/stderr"; then
        echo "Unexpected diagnostic for invalid fixture: $name" >&2
        exit 1
    fi
done


for input in tests/fixtures/wrap_*.bib tests/fixtures/escape_*.bib; do
    diagnostic="$input.format.stderr.expected"
    if [ ! -f "$diagnostic" ]; then
        continue
    fi
    name=$(basename "$input")
    output="$tmpdir/$name.out"
    if "$program" -o "$output" "$input" > "$tmpdir/stdout" \
            2> "$tmpdir/stderr"; then
        echo "Unbreakable fixture accepted: $name" >&2
        exit 1
    fi
    if [ -e "$output" ] || [ -s "$tmpdir/stdout" ]; then
        echo "Unbreakable fixture wrote output: $name" >&2
        exit 1
    fi
    if ! grep -Fq "$(cat "$diagnostic")" "$tmpdir/stderr"; then
        echo "Unexpected diagnostic for unbreakable fixture: $name" >&2
        exit 1
    fi
done

# Field priorities are configurable; unknown fields remain stable.
cat > "$tmpdir/fields.bib" <<'EOF'
@article{x, year={2024}, annotation={N}, author={A}, title={T}, zeta={Z}, alpha={Q}}
EOF
cat > "$tmpdir/fields.expected" <<'EOF'
@article{x,
  year                = {2024},
  title               = {T},
  author              = {A},
  annotation          = {N},
  zeta                = {Z},
  alpha               = {Q},
}
EOF
"$program" --field-order 'year,title,author,annotation' \
    "$tmpdir/fields.bib" > "$tmpdir/fields.out"
cmp "$tmpdir/fields.expected" "$tmpdir/fields.out"

cat > "$tmpdir/fields.original-order" <<'EOF'
@article{x,
  year                = {2024},
  annotation          = {N},
  author              = {A},
  title               = {T},
  zeta                = {Z},
  alpha               = {Q},
}
EOF
"$program" --field-order none "$tmpdir/fields.bib" \
    > "$tmpdir/fields.out"
cmp "$tmpdir/fields.original-order" "$tmpdir/fields.out"

for invalid in 'author,AUTHOR' 'year,' 'year,,title' 'year,!bad' ''; do
    if "$program" --field-order "$invalid" "$tmpdir/fields.bib" \
            > /dev/null 2>&1; then
        echo "Invalid field priorities accepted: $invalid" >&2
        exit 1
    fi
done
if "$program" --field-order > /dev/null 2>&1; then
    echo 'Missing field priority was accepted' >&2
    exit 1
fi

cmp "$tmpdir/input.bib" "$tmpdir/hardlink.bib"

"$program" --sort-by key tests/fixtures/sort_entries.bib \
    > "$tmpdir/sorted.bib"
cmp tests/fixtures/sort_entries.bib.expected "$tmpdir/sorted.bib"

"$program" --sort-by year tests/fixtures/sort_by_year.bib \
    > "$tmpdir/sorted_year.bib"
cmp tests/fixtures/sort_by_year.bib.expected "$tmpdir/sorted_year.bib"

"$program" --sort-by none tests/fixtures/sort_disabled.bib \
    > "$tmpdir/unsorted.bib"
cmp tests/fixtures/sort_disabled.bib.expected "$tmpdir/unsorted.bib"

for sort in '' 'year,' 'year,YEAR' 'year,,author' '!illegal'; do
    if "$program" --sort-by "$sort" tests/fixtures/sort_entries.bib \
            > "$tmpdir/invalid-sort.out" 2> "$tmpdir/invalid-sort.err"; then
        echo "Invalid entry sort accepted: $sort" >&2
        exit 1
    fi
done

if "$program" -o "$tmpdir/cycle.bib" \
        tests/fixtures/sort_crossref_cycle.bib \
        > "$tmpdir/cycle.stdout" 2> "$tmpdir/cycle.stderr"; then
    echo 'Cyclic crossref accepted' >&2
    exit 1
fi
if [ -e "$tmpdir/cycle.bib" ] || [ -s "$tmpdir/cycle.stdout" ]; then
    echo 'Cyclic crossref produced output' >&2
    exit 1
fi
grep -q 'Cyclic crossref dependencies' "$tmpdir/cycle.stderr"

cp tests/fixtures/sort_entries.bib "$tmpdir/in-place-sort.bib"
"$program" -i --sort-by key "$tmpdir/in-place-sort.bib" \
    > "$tmpdir/in-place-sort.stdout"
cmp tests/fixtures/sort_entries.bib.expected "$tmpdir/in-place-sort.bib"
if [ -s "$tmpdir/in-place-sort.stdout" ]; then
    echo 'In-place entry sorting produced output on stdout' >&2
    exit 1
fi

cp tests/fixtures/sort_crossref_cycle.bib "$tmpdir/in-place-cycle.bib"
cp "$tmpdir/in-place-cycle.bib" "$tmpdir/in-place-cycle.original"
if "$program" -i "$tmpdir/in-place-cycle.bib" > /dev/null 2>&1; then
    echo 'Cyclic crossref was accepted for in-place formatting' >&2
    exit 1
fi
cmp "$tmpdir/in-place-cycle.original" "$tmpdir/in-place-cycle.bib"
printf 'CLI tests passed.\n'
