#!/bin/sh -eu

program=$1
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' 0

printf '%% comment\n@article{x,\n  title = {A %% value},\n}\n\000' \
    > "$tmpdir/input.bib"

cat > "$tmpdir/expected.bib" <<'EOF'
% comment
@article{x,
  title = {A \% value},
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

# Header comments retain their leading and following blank lines.
header_input=tests/fixtures/format_header_asmestyle.bib
header_expected="$header_input.expected"
"$program" "$header_input" > "$tmpdir/header.stdout"
cmp "$header_expected" "$tmpdir/header.stdout"
cp "$header_input" "$tmpdir/header-in-place.bib"
"$program" -i "$tmpdir/header-in-place.bib"
cmp "$header_expected" "$tmpdir/header-in-place.bib"
"$program" --check "$tmpdir/header-in-place.bib"

: > "$tmpdir/empty.bib"
"$program" "$tmpdir/empty.bib" > "$tmpdir/empty-output.bib"
cmp "$tmpdir/empty.bib" "$tmpdir/empty-output.bib"

"$program" --help > "$tmpdir/help.txt"
grep -q 'Usage: bibformat' "$tmpdir/help.txt"
grep -q -- '-s, --sort-by' "$tmpdir/help.txt"
grep -q -- '-f, --field-order' "$tmpdir/help.txt"

grep -q 'extract-dois' "$tmpdir/help.txt"

# DOI extraction preserves source order and skips comments and special entries.
cat > "$tmpdir/dois.bib" <<'EOF'
% doi = {10.0000/comment}
@comment{doi = {10.0000/ignored}}
@string{doi = "10.0000/macro"}
@article{A, DOI = {10.1111/gcbb.12245}}
@article{B,
  doi = "10.1016/j.enpol.2012.10.046",
  title = {doi = {10.0000/title}},
}
@article{C, doi = {10.1111/} # % separator comment
  "j.1530-9290.2012.00474.x"}
@article{D, doi = {  10.1111/gcbb.12245  }}
@article{E, doi = {}}
@article{F, title = {No DOI}}
@article{G, doi = {10.0000/ABC%20DEF}}
EOF
cat > "$tmpdir/dois.expected" <<'EOF'
10.1111/gcbb.12245
10.1016/j.enpol.2012.10.046
10.1111/j.1530-9290.2012.00474.x
10.1111/gcbb.12245
10.0000/ABC%20DEF
EOF
cp "$tmpdir/dois.bib" "$tmpdir/dois.original"
"$program" extract-dois "$tmpdir/dois.bib" > "$tmpdir/dois.stdout" \
    2> "$tmpdir/dois.stderr"
cmp "$tmpdir/dois.expected" "$tmpdir/dois.stdout"
cmp "$tmpdir/dois.original" "$tmpdir/dois.bib"
test ! -s "$tmpdir/dois.stderr"
"$program" extract-dois "$tmpdir/empty.bib" > "$tmpdir/dois.stdout"
test ! -s "$tmpdir/dois.stdout"
"$program" extract-dois "$tmpdir/input.bib" > "$tmpdir/dois.stdout"
test ! -s "$tmpdir/dois.stdout"
for option in -i --check -f -s; do
    if "$program" extract-dois "$option" "$tmpdir/dois.bib" \
            > /dev/null 2>&1; then
        echo "DOI extraction accepted formatting option $option" >&2
        exit 1
    fi
done
if "$program" extract-dois -o "$tmpdir/dois.out" "$tmpdir/dois.bib" \
        > /dev/null 2>&1; then
    echo 'DOI extraction accepted an output file' >&2
    exit 1
fi
test ! -e "$tmpdir/dois.out"
cmp "$tmpdir/dois.original" "$tmpdir/dois.bib"
for value in 'macro' '{10.0000/unclosed' '"10.0000/line
break"'; do
    printf '@article{A, doi={10.0000/valid}}\n@article{B, doi=%s}\n' \
        "$value" > "$tmpdir/dois-invalid.bib"
    if "$program" extract-dois "$tmpdir/dois-invalid.bib" \
            > "$tmpdir/dois.stdout" 2> "$tmpdir/dois.stderr"; then
        echo 'DOI extraction accepted an unsupported or malformed value' >&2
        exit 1
    fi
    test ! -s "$tmpdir/dois.stdout"
    test -s "$tmpdir/dois.stderr"
done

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

# Syntax diagnostics include a source location and the citation when known.
expect_syntax_diagnostic() {
    name=$1
    expected=$2
    if "$program" "$tmpdir/$name" > "$tmpdir/syntax.stdout" \
            2> "$tmpdir/syntax.stderr"; then
        echo "Malformed bibliography accepted: $name" >&2
        exit 1
    fi
    if [ -s "$tmpdir/syntax.stdout" ]; then
        echo "Malformed bibliography produced output: $name" >&2
        exit 1
    fi
    if ! grep -Fq "$tmpdir/$name$expected" "$tmpdir/syntax.stderr"; then
        echo "Unexpected syntax diagnostic for: $name" >&2
        cat "$tmpdir/syntax.stderr" >&2
        exit 1
    fi
}

cat > "$tmpdir/missing-field-comma.bib" <<'EOF'
@article{alpha,
  title = {Hello}
  year = {2026},
}
EOF
expect_syntax_diagnostic missing-field-comma.bib \
    ":3:3: citation 'alpha': Expected ',' after field value"

cat > "$tmpdir/missing-key-comma.bib" <<'EOF'
@book{beta title={Hello}}
EOF
expect_syntax_diagnostic missing-key-comma.bib \
    ":1:12: citation 'beta': Expected ',' after citation key"

cat > "$tmpdir/extra-brace.bib" <<'EOF'
@book{gamma, title={Hello}}}
EOF
expect_syntax_diagnostic extra-brace.bib \
    ":1:28: citation 'gamma': Unexpected closing brace after BibTeX entry"

cat > "$tmpdir/parenthesis-brace.bib" <<'EOF'
@misc(delta, title={Hello}})
EOF
expect_syntax_diagnostic parenthesis-brace.bib \
    ":1:27: citation 'delta': Unexpected closing brace in BibTeX entry"

cat > "$tmpdir/missing-entry-brace.bib" <<'EOF'
@article{epsilon, title={Hello}
EOF
expect_syntax_diagnostic missing-entry-brace.bib \
    ":1:9: citation 'epsilon': Unterminated BibTeX entry"

cat > "$tmpdir/missing-value-brace.bib" <<'EOF'
@article{zeta, title={Hello
EOF
expect_syntax_diagnostic missing-value-brace.bib \
    ":1:22: citation 'zeta': Unterminated braced BibTeX value"

cat > "$tmpdir/missing-quote.bib" <<'EOF'
@article{eta,
  title = "Hello
EOF
expect_syntax_diagnostic missing-quote.bib \
    ":2:11: citation 'eta': Unterminated quoted BibTeX value"

cat > "$tmpdir/unmatched-quoted-brace.bib" <<'EOF'
@article{theta, title="Hello } world"}
EOF
expect_syntax_diagnostic unmatched-quoted-brace.bib \
    ":1:30: citation 'theta': Unmatched brace in quoted value"

cat > "$tmpdir/broken-header.bib" <<'EOF'
@article theta, title={Hello}
EOF
expect_syntax_diagnostic broken-header.bib \
    ":1:10: Expected '{' or '(' after BibTeX entry type"

cat > "$tmpdir/broken-special.bib" <<'EOF'
@string{month jan}
EOF
expect_syntax_diagnostic broken-special.bib \
    ":1:15: Expected '=' after field name"
if grep -Fq "citation '" "$tmpdir/syntax.stderr"; then
    echo 'Special entry incorrectly reported a citation key' >&2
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
    if [ ! -f "$diagnostic" ] || [ -f "$input.allow-overwidth" ]; then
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
  year = {2024},
  title = {T},
  author = {A},
  annotation = {N},
  zeta = {Z},
  alpha = {Q},
}
EOF
"$program" --field-order 'year,title,author,annotation' \
    "$tmpdir/fields.bib" > "$tmpdir/fields.out"
cmp "$tmpdir/fields.expected" "$tmpdir/fields.out"

cat > "$tmpdir/fields.original-order" <<'EOF'
@article{x,
  year = {2024},
  annotation = {N},
  author = {A},
  title = {T},
  zeta = {Z},
  alpha = {Q},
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
    echo 'Missing input with --field-order was accepted' >&2
    exit 1
fi

cmp "$tmpdir/input.bib" "$tmpdir/hardlink.bib"

"$program" --sort-by key tests/fixtures/sort_entries.bib \
    > "$tmpdir/sorted.bib"
cmp tests/fixtures/sort_entries.bib.expected "$tmpdir/sorted.bib"

"$program" --field-order --sort-by year tests/fixtures/sort_by_year.bib \
    > "$tmpdir/sorted_year.bib"
cmp tests/fixtures/sort_by_year.bib.expected "$tmpdir/sorted_year.bib"

"$program" --sort-by none tests/fixtures/sort_disabled.bib \
    > "$tmpdir/unsorted.bib"
cmp tests/fixtures/sort_disabled.bib.expected "$tmpdir/unsorted.bib"

# Both options are independent and optional lists select the old defaults.
cat > "$tmpdir/order.bib" <<'EOF'
@article{zeta,
  title = {Z},
  year = {2024},
  author = {A},
}
@article{alpha,
  title = {A},
  year = {2023},
  author = {B},
}
EOF
"$program" "$tmpdir/order.bib" > "$tmpdir/order.default"
cmp "$tmpdir/order.bib" "$tmpdir/order.default"
"$program" --check "$tmpdir/order.bib"
"$program" --sort-by none --field-order none "$tmpdir/order.bib" \
    > "$tmpdir/order.none"
cmp "$tmpdir/order.default" "$tmpdir/order.none"
"$program" --sort-by "$tmpdir/order.bib" > "$tmpdir/order.entries"
"$program" --sort-by key "$tmpdir/order.bib" > "$tmpdir/order.explicit"
cmp "$tmpdir/order.entries" "$tmpdir/order.explicit"
test "$(grep '^@article' "$tmpdir/order.entries" | head -1)" = '@article{alpha,'
test "$(grep '^  ' "$tmpdir/order.entries" | head -1)" = '  title = {A},'
"$program" --field-order "$tmpdir/order.bib" > "$tmpdir/order.fields"
test "$(grep '^@article' "$tmpdir/order.fields" | head -1)" = '@article{zeta,'
test "$(grep '^  ' "$tmpdir/order.fields" | head -1)" = '  author = {A},'
"$program" --field-order --sort-by "$tmpdir/order.bib" \
    > "$tmpdir/order.both"
"$program" "$tmpdir/order.bib" --sort-by --field-order \
    > "$tmpdir/order.trailing"
cmp "$tmpdir/order.both" "$tmpdir/order.trailing"
"$program" --sort-by "$tmpdir/order.bib" --field-order \
    > "$tmpdir/order.middle"
cmp "$tmpdir/order.both" "$tmpdir/order.middle"
"$program" --sort-by --field-order -- "$tmpdir/order.bib" \
    > "$tmpdir/order.separator"
cmp "$tmpdir/order.both" "$tmpdir/order.separator"
"$program" --sort-by --field-order --check "$tmpdir/order.both"
"$program" --sort-by -o "$tmpdir/order.output" "$tmpdir/order.bib"
cmp "$tmpdir/order.entries" "$tmpdir/order.output"
"$program" -s "$tmpdir/order.bib" > "$tmpdir/order.short.entries"
cmp "$tmpdir/order.entries" "$tmpdir/order.short.entries"
"$program" -f "$tmpdir/order.bib" > "$tmpdir/order.short.fields"
cmp "$tmpdir/order.fields" "$tmpdir/order.short.fields"
"$program" -s -f "$tmpdir/order.bib" > "$tmpdir/order.short.both"
cmp "$tmpdir/order.both" "$tmpdir/order.short.both"
"$program" --sort-by year -f title "$tmpdir/order.bib" \
    > "$tmpdir/order.short.mixed"
"$program" -s year --field-order title "$tmpdir/order.bib" \
    > "$tmpdir/order.long.mixed"
"$program" --sort-by year --field-order title "$tmpdir/order.bib" \
    > "$tmpdir/order.custom"
cmp "$tmpdir/order.custom" "$tmpdir/order.short.mixed"
cmp "$tmpdir/order.custom" "$tmpdir/order.long.mixed"
"$program" "$tmpdir/order.bib" -s none -f none > "$tmpdir/order.short.none"
cmp "$tmpdir/order.default" "$tmpdir/order.short.none"
"$program" -s -f --check "$tmpdir/order.both"
if "$program" -s --sort-by "$tmpdir/order.bib" >/dev/null 2>&1; then
    echo 'Repeated -s and --sort-by accepted' >&2
    exit 1
fi
if "$program" --field-order -f "$tmpdir/order.bib" >/dev/null 2>&1; then
    echo 'Repeated --field-order and -f accepted' >&2
    exit 1
fi
if "$program" --sort-by --sort-by "$tmpdir/order.bib" >/dev/null 2>&1; then
    echo 'Repeated --sort-by accepted' >&2
    exit 1
fi
if "$program" --field-order --field-order "$tmpdir/order.bib" \
        >/dev/null 2>&1; then
    echo 'Repeated --field-order accepted' >&2
    exit 1
fi
# Crossref dependencies do not change input order unless entry sorting is on.
"$program" tests/fixtures/sort_crossref_cycle.bib > "$tmpdir/cycle.unsorted"
test "$(grep '^@article' "$tmpdir/cycle.unsorted" | head -1)" = '@article{beta,'
"$program" --check "$tmpdir/cycle.unsorted"

for sort in '' 'year,' 'year,YEAR' 'year,,author' '!illegal'; do
    if "$program" --sort-by "$sort" tests/fixtures/sort_entries.bib \
            > "$tmpdir/invalid-sort.out" 2> "$tmpdir/invalid-sort.err"; then
        echo "Invalid entry sort accepted: $sort" >&2
        exit 1
    fi
done

if "$program" --sort-by -o "$tmpdir/cycle.bib" \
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
if "$program" -i --sort-by "$tmpdir/in-place-cycle.bib" > /dev/null 2>&1; then
    echo 'Cyclic crossref was accepted for in-place formatting' >&2
    exit 1
fi
cmp "$tmpdir/in-place-cycle.original" "$tmpdir/in-place-cycle.bib"

# --check reports clean/different/invalid without writing a file.
if "$program" --check "$tmpdir/input.bib" \
        > "$tmpdir/check.stdout" 2> "$tmpdir/check.stderr"; then
    echo 'Unformatted input passed --check' >&2
    exit 1
else
    code=$?
    if [ "$code" -ne 1 ]; then
        echo "--check returned $code rather than 1 for changed input" >&2
        exit 1
    fi
fi
if [ -s "$tmpdir/check.stdout" ]; then
    echo '--check wrote to stdout' >&2
    exit 1
fi
"$program" --check "$tmpdir/expected.bib" > "$tmpdir/check.stdout"
if [ -s "$tmpdir/check.stdout" ]; then
    echo 'Clean --check wrote to stdout' >&2
    exit 1
fi
if "$program" --check "$tmpdir/invalid.bib" > /dev/null 2>&1; then
    echo 'Malformed bibliography passed --check' >&2
    exit 1
else
    code=$?
    if [ "$code" -ne 2 ]; then
        echo "Malformed --check returned $code rather than 2" >&2
        exit 1
    fi
fi
if "$program" --check -i "$tmpdir/input.bib" > /dev/null 2>&1; then
    echo '--check accepted -i' >&2
    exit 1
fi
if "$program" --check -o "$tmpdir/out.bib" "$tmpdir/input.bib" \
        > /dev/null 2>&1; then
    echo '--check accepted -o' >&2
    exit 1
fi

# Atomic writes preserve mode bits and do not touch unchanged files.
cp "$tmpdir/input.bib" "$tmpdir/mode.bib"
chmod 640 "$tmpdir/mode.bib"
original_inode=$(stat -c '%i' "$tmpdir/mode.bib")
"$program" -i "$tmpdir/mode.bib"
cmp "$tmpdir/expected.bib" "$tmpdir/mode.bib"
if [ "$(stat -c '%a' "$tmpdir/mode.bib")" != 640 ]; then
    echo 'In-place formatting changed file permissions' >&2
    exit 1
fi
if [ "$(stat -c '%i' "$tmpdir/mode.bib")" = "$original_inode" ]; then
    echo 'In-place formatting did not replace the inode atomically' >&2
    exit 1
fi
formatted_inode=$(stat -c '%i' "$tmpdir/mode.bib")
"$program" -i "$tmpdir/mode.bib"
if [ "$(stat -c '%i' "$tmpdir/mode.bib")" != "$formatted_inode" ]; then
    echo 'Already-formatted input was needlessly rewritten' >&2
    exit 1
fi

# Replacing an existing -o destination preserves its permissions.
printf 'old data\n' > "$tmpdir/existing-output.bib"
chmod 600 "$tmpdir/existing-output.bib"
"$program" -o "$tmpdir/existing-output.bib" "$tmpdir/input.bib"
cmp "$tmpdir/expected.bib" "$tmpdir/existing-output.bib"
if [ "$(stat -c '%a' "$tmpdir/existing-output.bib")" != 600 ]; then
    echo 'Replacing -o destination changed file permissions' >&2
    exit 1
fi

# Symbolic and hard links must never be silently detached.
cp "$tmpdir/input.bib" "$tmpdir/linked-input.bib"
ln "$tmpdir/linked-input.bib" "$tmpdir/second-link.bib"
cp "$tmpdir/linked-input.bib" "$tmpdir/linked-original.bib"
if "$program" -i "$tmpdir/linked-input.bib" > /dev/null 2>&1; then
    echo 'Hard-linked input was replaced' >&2
    exit 1
fi
cmp "$tmpdir/linked-original.bib" "$tmpdir/linked-input.bib"
cmp "$tmpdir/linked-original.bib" "$tmpdir/second-link.bib"
ln -s "$tmpdir/input.bib" "$tmpdir/input-symlink.bib"
if "$program" -i "$tmpdir/input-symlink.bib" > /dev/null 2>&1; then
    echo 'Symlink input was replaced' >&2
    exit 1
fi
if [ ! -L "$tmpdir/input-symlink.bib" ]; then
    echo 'Input symlink was destroyed' >&2
    exit 1
fi
if "$program" -o "$tmpdir/second-link.bib" "$tmpdir/input.bib" \
        > /dev/null 2>&1; then
    echo 'Hard-linked output was replaced' >&2
    exit 1
fi

# Output failure must not leave a temporary file or modify the input.
if "$program" -o "$tmpdir/nonexistent/output.bib" "$tmpdir/input.bib" \
        > /dev/null 2>&1; then
    echo 'Output to nonexistent directory succeeded' >&2
    exit 1
fi
if find "$tmpdir" -type f -name '*.bibformat-*' | grep -q .; then
    echo 'Temporary output files remain after formatting' >&2
    exit 1
fi
cmp "$tmpdir/input.bib" "$tmpdir/hardlink.bib"

# End-to-end integration fixtures must also pass the real CLI.
for input in tests/fixtures/integration_*.bib; do
    set --
    if [ -f "$input.order" ]; then
        set -- "$@" --field-order "$(cat "$input.order")"
    fi
    if [ -f "$input.sort" ]; then
        set -- "$@" --sort-by "$(cat "$input.sort")"
    fi
    "$program" "$@" "$input" > "$tmpdir/integration.out"
    cmp "$input.expected" "$tmpdir/integration.out"
    "$program" "$@" --check "$tmpdir/integration.out"
done
# Long top-level and inline comments must also pass through the CLI unchanged
# on a subsequent formatting pass.
for input in tests/fixtures/format_comment_*.bib; do
    "$program" "$input" > "$tmpdir/comment.out"
    cmp "$input.expected" "$tmpdir/comment.out"
    "$program" --check "$tmpdir/comment.out"
done
# An indivisible URL may exceed 80 columns and must remain unbroken.
"$program" --field-order none \
    tests/fixtures/format_long_url_ben2026.bib \
    > "$tmpdir/long-url.out"
cmp tests/fixtures/format_long_url_ben2026.bib.expected \
    "$tmpdir/long-url.out"
"$program" --field-order none --check "$tmpdir/long-url.out"
"$program" tests/fixtures/format_comment_url.bib \
    > "$tmpdir/comment-url.out"
cmp tests/fixtures/format_comment_url.bib.expected \
    "$tmpdir/comment-url.out"
"$program" --check "$tmpdir/comment-url.out"

# Duplicates are merged across special entries and fixed comment boundaries.
cat > "$tmpdir/duplicates.bib" <<'EOF'
@article{SharedKey,
  TITLE = {A Study},
  year = {2025},
}
% fixed boundary
@string{abbrev = {example}}
@article{sharedkey,
  title = "a study",
  AUTHOR = {Somebody},
  note = {Additional information},
}
@article{SHAREDKEY,
  author = {SOMEBODY},
  doi = {10.1234/example},
}
EOF
"$program" "$tmpdir/duplicates.bib" > "$tmpdir/deduplicated.bib"
if [ "$(grep -ci '^@article{sharedkey' "$tmpdir/deduplicated.bib")" != 1 ]; then
    echo 'Duplicate citation keys were not collapsed' >&2
    exit 1
fi
for field in title year author note doi; do
    if ! grep -q "^  $field = " "$tmpdir/deduplicated.bib"; then
        echo "Deduplication lost the $field field" >&2
        exit 1
    fi
done
grep -q '^% fixed boundary' "$tmpdir/deduplicated.bib"
grep -q '^@string{' "$tmpdir/deduplicated.bib"
"$program" --check "$tmpdir/deduplicated.bib"
if "$program" --check "$tmpdir/duplicates.bib" > /dev/null 2>&1; then
    echo 'Unmerged duplicate citations passed --check' >&2
    exit 1
else
    code=$?
    if [ "$code" != 1 ]; then
        echo 'Unmerged duplicate citations returned the wrong check status' >&2
        exit 1
    fi
fi

# Comments from removed entries and fields with internal comments survive.
cat > "$tmpdir/duplicate-comments.bib" <<'EOF'
@book{Commented, title={Book}}
@book{commented,
  % comment carried from removed entry
  title={BOOK}, % comment on shared field
  extra = % comment between field name and value
    {Extra},
  % trailing comment
}
EOF
"$program" "$tmpdir/duplicate-comments.bib" \
    > "$tmpdir/dedup-comments.out"
for comment in 'comment carried' 'comment on shared' \
        'comment between' 'trailing comment'; do
    if ! grep -q "$comment" "$tmpdir/dedup-comments.out"; then
        echo "Deduplication lost a comment: $comment" >&2
        exit 1
    fi
done
"$program" --check "$tmpdir/dedup-comments.out"

# An empty first occurrence may acquire all its fields from later entries.
printf '@book{Empty}\n@BOOK{empty, title={Filled}}\n' \
    > "$tmpdir/duplicate-empty.bib"
"$program" "$tmpdir/duplicate-empty.bib" > "$tmpdir/duplicate-empty.out"
grep -q '^  title = {Filled},' "$tmpdir/duplicate-empty.out"
"$program" --check "$tmpdir/duplicate-empty.out"

# Field disagreements and incompatible entry types must not write any output.
cat > "$tmpdir/duplicate-conflict.bib" <<'EOF'
@article{Conflicted, title={First}}
@article{conflicted, title={Different}}
EOF
cp "$tmpdir/duplicate-conflict.bib" "$tmpdir/duplicate-conflict.original"
if "$program" -o "$tmpdir/conflict-output.bib" \
        "$tmpdir/duplicate-conflict.bib" > "$tmpdir/conflict.stdout" \
        2> "$tmpdir/conflict.stderr"; then
    echo 'Conflicting duplicate fields were accepted' >&2
    exit 1
fi
if [ -e "$tmpdir/conflict-output.bib" ] || [ -s "$tmpdir/conflict.stdout" ]; then
    echo 'Conflicting duplicates produced output' >&2
    exit 1
fi
grep -q "citation 'conflicted': Conflicting duplicate field: title" \
    "$tmpdir/conflict.stderr"
if "$program" -i "$tmpdir/duplicate-conflict.bib" > /dev/null 2>&1; then
    echo 'Conflicting duplicate fields were written in place' >&2
    exit 1
fi
cmp "$tmpdir/duplicate-conflict.original" "$tmpdir/duplicate-conflict.bib"
if "$program" --check "$tmpdir/duplicate-conflict.bib" \
        > /dev/null 2>&1; then
    echo 'Conflicting duplicates passed --check' >&2
    exit 1
else
    code=$?
    if [ "$code" != 2 ]; then
        echo 'Conflicting duplicates returned the wrong check status' >&2
        exit 1
    fi
fi
printf '@article{X}\n@book{x}\n' > "$tmpdir/duplicate-types.bib"
if "$program" "$tmpdir/duplicate-types.bib" \
        > "$tmpdir/types.stdout" 2> "$tmpdir/types.stderr"; then
    echo 'Conflicting duplicate entry types were accepted' >&2
    exit 1
fi
grep -q 'Conflicting entry types' "$tmpdir/types.stderr"

# A conflict introduced by a third duplicate must be detected as well.
cat > "$tmpdir/duplicate-triple.bib" <<'EOF'
@book{Three, title={Shared}}
@book{three, note={First}}
@book{THREE, note={Second}}
EOF
if "$program" "$tmpdir/duplicate-triple.bib" \
        > /dev/null 2> "$tmpdir/triple.stderr"; then
    echo 'Third-occurrence field conflict was accepted' >&2
    exit 1
fi
grep -q 'Conflicting duplicate field: note' "$tmpdir/triple.stderr"

printf 'CLI tests passed.\n'
