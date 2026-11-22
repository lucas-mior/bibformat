# bibformat

A C11 BibTeX formatter under development, using `cbase` only.

## Build

```sh
./build.sh build
./build.sh test
```

## Current CLI (Stage 8)

```sh
bibformat input.bib                  # formatted bibliography to stdout
bibformat -i input.bib               # format the input file in place
bibformat -o output.bib input.bib    # formatted bibliography to another file
bibformat --field-order 'year,author,title' input.bib
bibformat --field-order none input.bib
bibformat --sort-by year,author,key input.bib
bibformat --sort-by none input.bib
bibformat --help
```

The source-preserving scanner identifies top-level text and comments, regular
entries, `@string`, `@preamble`, and `@comment`. The parser records citation
keys, fields, and braced, quoted, or bare value parts, including `#`
concatenations, as original byte ranges.

The formatter uses two-space field indentation, aligned `=` operators (column
23), lowercase entry types and field names, braced string literals, and trailing
commas. `#` concatenations preserve their component values; macros are never
expanded. Ordinary parenthesized entries are normalized to braces.

Long braced and quoted values wrap at whitespace boundaries up to 80 UTF-8
display columns. Short values stay on one line with their original internal
spaces. Longer values use an opening `{` on the assignment line, indented
continuation lines, and a closing `},` on its own line. Existing paragraph
breaks are retained. Explicit double spaces within a paragraph are retained
when they fit on the same output line. Long `#` concatenations can also wrap at
their separators.

Ordinary braced text can wrap at whitespace without losing its braces.
Whole-field capitalization protection, such as `title = {{Long Title ...}}`,
is kept as `{{` and `}}` around the wrapped contents. LaTeX control sequences
and their attached arguments, as well as inline math spans, remain atomic.
If a protected TeX token, bare value, or citation-key header cannot fit, the
formatter reports a source-position diagnostic and produces no output.
Multiline protected TeX commands that cannot safely be reflowed are rejected.

Unescaped `%` signs inside braced and quoted field literals are escaped.
Existing `\%` stays unchanged; an even number of consecutive backslashes
before `%` means the percent is still unescaped. The added backslash counts
toward the 80-column limit, and unsafe over-width output is rejected.

URL-oriented fields (`url`, `doi`, and `file`) are left untouched to preserve
percent-encoded data. Inside other fields, the formatter preserves URL
arguments of `\url`, `\path`, `\nolinkurl`, and the first argument of
`\href`. It also preserves `\verb` and `\lstinline` bodies. The displayed
text argument of `\href` is escaped normally. Unknown LaTeX verbatim
constructs are not interpreted. `@preamble` expressions are preserved without
percent escaping.

### Field ordering

Stage 7 sorts fields within ordinary entries, with case-insensitive priorities.
The default priority is:

```text
author,editor,title,journal,booktitle,year,volume,number,pages,publisher,
address,month,doi,url,annotation,abstract,note
```

Pass `--field-order 'year,author,title'` to replace this list. Unlisted fields
are placed after the listed fields in their **original relative order**. The
sort is stable and does not discard unknown fields. Use `--field-order none` to
leave all fields in their original order. Invalid or duplicate priority names
are rejected.

Comments on their own lines immediately preceding a field travel with that
field. An inline comment after a field travels with the preceding field.
Standalone comments after the final field remain at the end of the entry.
Comments between parts of a concatenated value, or between a field name and
its value, cause that particular field to be preserved verbatim to prevent
comment loss. Such preserved fields can retain noncanonical formatting and
unescaped percent signs. Top-level comments and special entries stay at their
original positions.

### Entry ordering

By default entries are sorted case-insensitively by citation key. Use
`--sort-by 'year,author,title'` to sort by multiple fields; the citation key
always serves as the final tie-breaker. Missing fields sort after present
fields, and equal keys preserve their original relative order. Unexpanded
values are compared lexicographically, ignoring ASCII case and normalizing
whitespace for stable reformatting. Macros are not evaluated. Use
`--sort-by none` to disable entry ordering.

Top-level `%` comments are **fixed sorting boundaries**, not comments attached
to the next entry. The formatter sorts ordinary entries only within each run
of entries separated by whitespace. Non-whitespace top-level text, `@comment`,
`@string`, and `@preamble` also delimit runs and remain at fixed positions.
Whitespace between entries remains at its original position. An entry's own
field comments move with its fields and entry.

Within one sortable run, `crossref` dependencies require child entries to
precede their parent entries even if that overrides the configured sort keys.
Cycles are rejected with a source diagnostic; dependencies spanning different
runs are not reordered across fixed boundaries.

The CLI refuses to use the input as `--output`, including through hard
links and symlinks on Unix. Use `-i` to explicitly overwrite the input
after parsing and formatting succeed. In-place writes are not yet atomic;
safe replacement is deferred to Stage 9. Input files are read using
`cbase`'s `read_entire_file`, which currently supports files smaller than 2 GiB.

## Tests

`build.sh test` runs CLI tests, standalone scanner/parser/formatter/escaping/
sorting tests, and golden fixtures in `tests/fixtures/`.

Every `.bib` fixture has a matching `.bib.expected` file. `scan_*` and
`parse_*` fixtures verify lossless source reconstruction and AST invariants.
`format_*`, `wrap_*`, `escape_*`, and `sort_*` fixtures compare formatted
bytes **exactly** with `.expected` and verify idempotence. These fixtures also
check the 80-column limit. A fixture may specify a custom field order in an
optional `.bib.order` file (field priorities) and `.bib.sort` file (entry
sort priorities), each containing a comma-separated list or `none`.
Invalid parser fixtures use `.bib.stderr.expected`, and unsupported wrapping
cases use `.bib.format.stderr.expected`. The runner discovers fixtures
automatically and does not rewrite golden outputs.
