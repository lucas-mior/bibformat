# bibformat

A C11 BibTeX formatter under development, using `cbase` only.

## Build

```sh
./build.sh build
./build.sh test
```

## Current CLI (Stage 1)

```sh
bibformat input.bib                  # unchanged bytes to stdout
bibformat -o output.bib input.bib    # unchanged bytes to a new file
bibformat --help
```

Stage 1 provides argument parsing and file I/O only. It does not parse,
validate, sort, or format BibTeX yet. It refuses to write to the input file
itself, including through hard links and symlinks on Unix.

Input files are read with `cbase`'s `read_entire_file`, which currently
supports files smaller than 2 GiB. Safe in-place replacement is deferred to a
later stage.

Stages 2 and 3 will add a source-preserving tokenizer and BibTeX parser.
