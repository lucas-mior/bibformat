# bibformat

A C11 BibTeX formatter using `cbase` only.

## Build

```sh
./build.sh build
./build.sh test
```

## CLI (Stage 9)

```sh
bibformat input.bib                  # formatted bibliography to stdout
bibformat -i input.bib               # format the input file in place
bibformat -o output.bib input.bib    # formatted bibliography to another file
bibformat --field-order input.bib     # standard field priorities
bibformat --field-order 'year,author,title' input.bib
bibformat --field-order none input.bib
bibformat --sort-by input.bib         # sort entries by citation key
bibformat --sort-by year,author,key input.bib
bibformat --sort-by none input.bib
bibformat -s -f input.bib             # both standard orders
bibformat --check input.bib            # do not write, check formatting status
bibformat extract-dois input.bib     # DOI fields, one per line to stdout
bibformat --help
```

The source-preserving scanner identifies top-level text and comments, regular
entries, `@string`, `@preamble`, and `@comment`. The parser records citation
keys, fields, and braced, quoted, or bare value parts, including `#`
concatenations, as original byte ranges.

### Supported input files

Only UTF-8 text is supported. An optional initial UTF-8 byte order mark (BOM)
is excluded from scanning and preserved in formatted bibliographies. No BOM
is added to files that did not contain one, and DOI lists never receive a BOM
from the input file. LF and CRLF line endings are supported.

The entire input byte buffer is validated before scanning. Invalid UTF-8,
UTF-16 and UTF-32, embedded NUL bytes, DEL (U+007F), and C0/C1 control
characters are rejected. The only permitted C0 controls are tab (U+0009),
LF (U+000A), and CR (U+000D).

The filename extension is not used to validate content. A document is
accepted if it is empty, contains only whitespace and explicit `%` comment
lines, or contains at least one recognizable BibTeX entry or directive and
passes syntax validation. `@comment`, `@string`, and `@preamble` count as
recognizable constructs; unknown ordinary entry types are also supported.
For comment-only files, `%` must be the first non-whitespace character on
its line.

Arbitrary top-level text is permitted around recognizable BibTeX constructs.
Unlike classic BibTeX, however, bibformat rejects nonempty documents consisting
solely of unmarked text (implicit comments). This protects against accidental
formatting of unrelated text files. It is not a perfect file-type detector:
an unrelated document containing valid BibTeX constructs may still be accepted.

Invalid input is rejected in every CLI mode before any formatted data or
DOI list is written. In particular, `-i` does not replace the input, and
`-o` does not create or overwrite a destination for invalid input.

### DOI extraction

`bibformat extract-dois input.bib` prints nonempty `doi` fields from ordinary
entries to stdout, one per line, in input order (including duplicates).
Field names are case-insensitive. Braced and quoted literals and their `#`
concatenations are supported. Surrounding whitespace is removed; DOI text
and case are otherwise preserved. Bare value parts (including string macros)
and internal line breaks are rejected with a syntax diagnostic; no partial
list is written. Comments and special entries are ignored. The input file
is never modified, and formatting options cannot be combined with this command.

### Syntax diagnostics

Invalid input diagnostics are printed to stderr. Malformed entries report the
input filename, 1-based line and Unicode code-point column, and citation key
when one can be identified. Byte-validation errors also report the zero-based
physical byte offset. The initial BOM does not count toward the column;
tabs and combining characters each count as one code point, not as display
width. For example:

```text
references.bib:23:3: citation 'smith2026': Expected ',' after field value
```

Errors include missing separators and assignments, unmatched or unclosed
braces, unterminated quotations, and malformed entry headers. The scanner
locates the opening delimiter when an entry or quoted value is left open;
other errors point to the unexpected token. Special entries such as
`@string` and `@preamble` report a location without inventing a citation key.
No output file is written when syntax validation fails.

Byte and structural validation also report actionable errors, for example:

```text
references.bib:1:1: Unsupported encoding: UTF-16 LE; use UTF-8 (byte offset 0).
references.bib:2:5: Unexpected control character in UTF-8 input: U+001B (byte offset 24).
input.txt:1:1: Invalid BibTeX input: no recognizable bibliography entries, directives or comment-only content
```

Normal processing returns status `0` on success or `1` on error; `--check`
uses the separate status convention described below.

The formatter uses two-space field indentation, exactly one space on each
side of `=`, lowercase entry types and field names, braced string literals,
and trailing commas. `#` concatenations preserve their component values;
macros are never expanded. Ordinary parenthesized entries are normalized to braces.

Long braced and quoted values wrap at whitespace boundaries up to 80 UTF-8
display columns. Short values stay on one line with their original internal
spaces. For a long field, the line ends with `=`, and the value begins on the
next line (four-space indent). Continuation lines align after the opening
braces; the final word and closing braces stay together on the same line.
For example:

```bibtex
  title =
    {{Part-Load Performance Analysis of a Modular Biomass Boiler With a Combined
      Heat and Power Industrial Rankine Cycle and Supplementary sCO$_2$ Brayton
      Cycle}},
```

This layout introduces no new whitespace immediately inside the value braces,
including capitalization-protecting `{{...}}` groups. The closing braces and
trailing comma count toward the line limit. Existing paragraph breaks are
retained. Explicit double spaces within a paragraph are retained when they
fit on the same output line. Long `#` concatenations can wrap at separators
without adding whitespace immediately inside a braced part. `@preamble`
expressions have no assignment sign, so they wrap after the preamble header
instead.

Ordinary braced text can wrap at whitespace without losing its braces.
Whole-field capitalization protection, such as `title = {{Long Title ...}}`,
is kept as `{{` and `}}` around the wrapped contents. LaTeX control sequences
and their attached arguments, as well as inline math spans, remain atomic.
Indivisible tokens (URLs, bare values, long TeX commands, citation keys,
and words without safe breakpoints) may exceed 80 columns. They are never
split or rejected solely because of their width. The formatter still wraps
ordinary prose and `#` concatenations at available breakpoints. Multiline
protected TeX commands that cannot safely be reflowed are rejected.

Unescaped `%` signs inside braced and quoted field literals are escaped.
Existing `\%` stays unchanged; an even number of consecutive backslashes
before `%` means the percent is still unescaped. The added backslash counts
toward the 80-column limit. Unbreakable tokens are exempt from that limit.

URL-oriented fields (`url`, `doi`, and `file`) are left untouched to preserve
percent-encoded data. Inside other fields, the formatter preserves URL
arguments of `\url`, `\path`, `\nolinkurl`, and the first argument of
`\href`. It also preserves `\verb` and `\lstinline` bodies. The displayed
text argument of `\href` is escaped normally. Unknown LaTeX verbatim
constructs are not interpreted. `@preamble` expressions are preserved without
percent escaping.

### Field ordering

Fields retain their original order unless `--field-order` (`-f`) is specified.
The bare `--field-order` option enables sorting within ordinary entries
using the following case-insensitive priorities:

```text
author,year,title,doi,editor,journal,booktitle,volume,number,pages,
publisher,address,month,url,annotation,abstract,note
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
its value, cause that particular field to retain its original value syntax.
Such preserved fields can retain noncanonical formatting and unescaped percent
signs. Their `%` comments are still wrapped to the column limit. Top-level
comments and special entries stay at their original positions.

Long `%` comments, including top-level, field-associated, and inline comments,
are wrapped to 80 UTF-8 display columns wherever whitespace permits. Each
continuation line starts with a new `%` marker. Whitespace at wrap points may
be normalized, but indivisible tokens such as complete URLs are never split,
even if the resulting comment line exceeds 80 columns. Inline continuations use
three-space indentation to keep them attached to their field on subsequent
formatting passes; ordinary field comments use two spaces. Top-level `%`
comments still separate independently sorted sections even after wrapping.
The contents of `@comment{...}` blocks remain untouched because they can
contain arbitrary BibTeX text, including non-prose material.

### Entry ordering

Entries retain their original order unless `--sort-by` (`-s`) is specified.
The bare `--sort-by` option sorts case-insensitively by citation key. Use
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

When entry sorting is enabled, within one sortable run `crossref` dependencies
require child entries to
precede their parent entries even if that overrides the configured sort keys.
Cycles are rejected with a source diagnostic; dependencies spanning different
runs are not reordered across fixed boundaries. With sorting disabled, no
crossref-based reordering or cycle check is performed.

The two sorting options are independent and can be combined. For example,
`bibformat --sort-by --field-order input.bib` enables both standard orders,
as does `bibformat -s -f input.bib`. The short options accept the same optional
lists as their long forms.
Each option may appear before or after the input filename. A `.bib` filename
is treated as the input rather than an optional list if no input has yet been
specified. To disambiguate unusual filenames, put the input first or separate
it with `--`, as in `bibformat --sort-by -- input`.

### Duplicate citations

Ordinary entries with the same citation key (case-insensitively) are merged,
including across comments, `@string`, and other sorting boundaries. The first
entry supplies the citation key and entry type; fields occurring only in later
entries are added without discarding unknown fields or their associated `%`
comments. The original field-order and entry-sort options remain effective.

Shared field names and values are compared case-insensitively, with wrapped
whitespace normalized and enclosing quotes or braces ignored for comparison.
For concatenated values, corresponding `#` parts must match. If a field's
values conflict, or matching citation keys have different entry types, the
formatter reports a source location and fails without producing an output
file or replacing an existing one. Empty field values count as present and
must match other occurrences; they are not silently overwritten. `@string`
and other special entries are not deduplicated.

### Validation and safe output

The formatter validates the encoding and structure of generated output using
the same acceptance rules as input (including UTF-8 and control characters),
then reparses and formats it a second time, requiring the two outputs to
match exactly (idempotence). Validation occurs
before writing to stdout or to a file. Unsupported or invalid output produces
an error and does not replace a destination.

`--check` produces no bibliography on stdout and never writes the file.
Its exit statuses are:

- `0`: input is already formatted according to the selected options;
- `1`: the formatter would change the file;
- `2`: an invalid argument, I/O error, invalid input, or formatting failure.

`--check` cannot be combined with `-i` or `--output`. `-i` skips replacement
when the file is already formatted.

On Unix, `-i` and `--output` write a temporary file in the destination's own
directory, flush and sync its contents, and atomically rename it into place.
For an existing file, the mode and owner/group are preserved; a new file uses
the process umask. After rename, the containing directory is synced when
supported. If syncing the directory fails, a warning is issued: the replacement
has already occurred, but its crash durability cannot be guaranteed.

The formatter refuses to replace symlinks, multiply hard-linked paths, and
non-regular destinations. In-place writes check that the original input bytes
and filesystem identity have not changed before replacement. `--output` may
replace an existing regular destination but may not point to the input file or
one of its links. Atomic replacement is unavailable on non-Unix targets (the
tool refuses file writes there rather than falling back to truncating writes).

The atomic writer preserves Unix mode bits and ownership, but does not copy
extended attributes or ACLs. Concurrent filesystem changes between the final
check and rename remain a potential race. Input reading uses `cbase`'s
`read_entire_file`, supporting files smaller than 2 GiB.

## Tests

`build.sh test` runs CLI tests, standalone scanner/parser/formatter/escaping/
sorting/deduplication/validation tests, and golden fixtures in `tests/fixtures/`.

Every `.bib` fixture has a matching `.bib.expected` file. `scan_*` and
`parse_*` fixtures verify lossless source reconstruction and AST invariants.
`format_*`, `wrap_*`, `escape_*`, `sort_*`, and `integration_*` fixtures
compare formatted bytes **exactly** with `.expected` and verify idempotence. These fixtures also
check the 80-column limit. Fixtures with intentionally overlong indivisible
tokens use an optional `.bib.allow-overwidth` marker. A fixture may specify a
custom field order in an optional `.bib.order` file (field priorities) and
`.bib.sort` file (entry sort priorities), each containing a comma-separated
list or `none`. Without these files, fixtures preserve the corresponding
input order.
Invalid parser fixtures use `.bib.stderr.expected`, and unsupported wrapping
cases use `.bib.format.stderr.expected`. The runner discovers fixtures
automatically and does not rewrite golden outputs.

The integration fixtures exercise mixed field and entry sorting, comments as
fixed boundaries, `crossref`, string macros, combined option overrides,
UTF-8, long protected titles, escaping, and a multi-entry bibliography. The
CLI tests verify check-mode exit codes, permission preservation, atomic file
replacement, unchanged-file no-op behavior, link safety, and failed writes.
They also check invalid-input rejection in every mode, diagnostic locations,
UTF-8 BOM preservation, and unchanged input/destination contents and metadata
(excluding access time) when validation fails. DOI extraction tests verify
that failures do not emit a partial list.

The standalone validation tests include deterministic randomized byte buffers
of length 0–64, without requiring a terminating NUL. They exercise arbitrary
bytes, valid printable prefixes and UTF-8 sequences, truncated multibyte
sequences, and embedded NUL bytes. A fixed seed makes failures reproducible.
The tests check rejection offsets and diagnostic invariants; they are not an
exhaustive fuzzing proof.

Top-level `%` comment blocks retain their position. Existing leading blank
lines, blank lines separating comment groups, and blank lines between a
comment and the next entry are preserved up to one blank line. Final output
normalization removes trailing spaces and tabs from every line (including
the last line), and collapses runs of three or more line endings to two,
including whitespace-only lines. LF and CRLF line endings are supported.
The golden fixtures named `format_header_*.bib` cover these boundaries.

The `format_long_url_ben2026.bib` fixture contains the original EPE BEN2026
entry and its exact expected formatting. Its `.order` file contains `none`,
so the example explicitly retains the supplied field order, which is also
the default behavior. The long URL is kept on the `url = {...},` line.
