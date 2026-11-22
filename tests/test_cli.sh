#!/bin/sh -eu

program=$1
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' 0

printf '%% comment\n@article{x,\n  title = {A %% value},\n}\n\000' \
    > "$tmpdir/input.bib"

"$program" "$tmpdir/input.bib" > "$tmpdir/stdout.bib"
cmp "$tmpdir/input.bib" "$tmpdir/stdout.bib"

"$program" -o "$tmpdir/output.bib" "$tmpdir/input.bib"
cmp "$tmpdir/input.bib" "$tmpdir/output.bib"

"$program" --output "$tmpdir/output2.bib" -- "$tmpdir/input.bib"
cmp "$tmpdir/input.bib" "$tmpdir/output2.bib"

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

cmp "$tmpdir/input.bib" "$tmpdir/hardlink.bib"
printf 'CLI tests passed.\n'
