#if !defined(MAIN_C)
#define MAIN_C

#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bibformat.h"
#include "bib_tokenize.c"
#include "bib_parse.c"
#include "bib_format.c"
#include "bib_dedup.c"
#include "bib_validate.c"
#include "bib_io.c"

static void
bib_print_usage(void) {
    fmt_printf("Usage: bibformat [-i | --output FILE | --check] INPUT.bib\n"
               "       bibformat extract-dois INPUT.bib\n"
               "       bibformat --help\n");
    fmt_printf("\nCommands:\n"
               "  extract-dois      Print DOI fields, one per line.\n");
    fmt_printf("\nOptions:\n"
               "  -i                 Change INPUT.bib in place.\n"
               "  -o, --output FILE  Write to FILE or stdout by default.\n"
               "  -f, --field-order [LIST]  Sort fields by priority.\n");
    fmt_printf("                         Without LIST: standard priorities.\n"
               "  -s, --sort-by [LIST]   Sort entries by key or field names.\n"
               "                         Without LIST: citation key.\n");
    fmt_printf("      --check         Report if INPUT.bib needs formatting.\n"
               "  -h, --help         Show this help.\n"
               "\n"
               "Input order is preserved unless sorting is requested.\n"
               "Use comma-separated names or none for either LIST.\n"
               "Entries sort between comments and special entries.\n");
    fmt_printf("Input must be UTF-8; an optional initial BOM is preserved.\n"
               "Binary data and prohibited control characters are rejected.\n");
    fmt_printf("Empty and explicit comment-only files are accepted.\n"
               "Other files must contain recognizable BibTeX constructs.\n");
    fmt_printf("No .bib extension is required. Invalid input is not written.\n"
               "Exit status: 0 on success, 1 on error (2 with --check).\n");
    fmt_printf("With --check: 0 if unchanged, 1 if formatting is needed.\n");
    fmt_printf("Diagnostic lines and Unicode code-point columns start at 1;\n"
               "byte offsets start at 0. An initial BOM has no column.\n");
    return;
}

static bool
bib_has_order_argument(int32 argc, char **argv, int32 index, bool has_input) {
    char *next;

    if (index + 1 >= argc) {
        return false;
    }

    next = argv[index + 1];
    if (next[0] == '-') {
        return false;
    }

    if (has_input) {
        return true;
    }
    if (ends_with(next, strlen32(next), SL(".bib"))) {
        return false;
    }

    for (int32 i = index + 2; i < argc; i += 1) {
        char *arg = argv[i];
        int32 length = strlen32(arg);

        if (STREQUAL(arg, length, "--")) {
            return i + 1 < argc;
        }

        if (STREQUAL(arg, length, "-o")
                || STREQUAL(arg, length, "--output")) {
            i += 1;
            continue;
        }

        if (arg[0] != '-') {
            return true;
        }
    }

    return false;
}

static bool
bib_parse_args(int32 argc, char **argv, BibOptions *options) {
    bool options_ended = false;
    int32 start = 1;

    if (argc > 1 && STREQUAL(argv[1], strlen32(argv[1]), "extract-dois")) {
        options->extract_dois = true;
        start += 1;
    }
    for (int32 i = start; i < argc; i += 1) {
        char *arg = argv[i];
        int32 arg_len = strlen32(arg);

        if (!options_ended && STREQUAL(arg, arg_len, "--")) {
            options_ended = true;
            continue;
        }
        if (!options_ended && (STREQUAL(arg, arg_len, "-h")
                               || STREQUAL(arg, arg_len, "--help"))) {
            options->show_help = true;
            return true;
        }

        if (!options_ended && STREQUAL(arg, arg_len, "--check")) {
            options->check_only = true;
            continue;
        }

        if (!options_ended && STREQUAL(arg, arg_len, "-i")) {
            options->in_place = true;
            continue;
        }
        if (!options_ended && (STREQUAL(arg, arg_len, "-o")
                               || STREQUAL(arg, arg_len, "--output"))) {
            if (options->output_path != NULL || i + 1 >= argc) {
                error("Option %s requires one output filename.\n", arg);
                return false;
            }

            i += 1;
            options->output_path = argv[i];
            options->output_path_len = strlen32(options->output_path);
            if (options->output_path_len <= 0) {
                error("Output filename must not be empty.\n");
                return false;
            }

            continue;
        }
        if (!options_ended && (STREQUAL(arg, arg_len, "-f")
                               || STREQUAL(arg, arg_len, "--field-order"))) {
            if (options->field_order != NULL) {
                error("Option %s may only be specified once.\n", arg);
                return false;
            }

            options->field_order = bib_default_field_order;
            options->field_order_len = SIZEOF(bib_default_field_order) - 1;
            if (bib_has_order_argument(argc, argv, i,
                                       options->input_path != NULL)) {
                i += 1;
                options->field_order = argv[i];
                options->field_order_len = strlen32(argv[i]);
            }

            continue;
        }
        if (!options_ended && (STREQUAL(arg, arg_len, "-s")
                               || STREQUAL(arg, arg_len, "--sort-by"))) {
            if (options->entry_order != NULL) {
                error("Option %s may only be specified once.\n", arg);
                return false;
            }

            options->entry_order = "key";
            options->entry_order_len = 3;
            if (bib_has_order_argument(argc, argv, i,
                                       options->input_path != NULL)) {
                i += 1;
                options->entry_order = argv[i];
                options->entry_order_len = strlen32(argv[i]);
            }

            continue;
        }
        if (!options_ended && arg[0] == '-') {
            error("Unknown option: %s\n", arg);
            return false;
        }

        if (options->input_path != NULL) {
            error("Expected one input file, got another: %s\n", arg);
            return false;
        }

        options->input_path = arg;
        options->input_path_len = arg_len;
    }

    if (options->input_path == NULL || options->input_path_len <= 0) {
        error("Missing input .bib filename.\n");
        return false;
    }

    if (options->extract_dois && (options->check_only || options->in_place
                                 || options->output_path || options->field_order
                                 || options->entry_order)) {
        error("Command extract-dois cannot use formatting options.\n");
        return false;
    }

    if (options->check_only && (options->in_place
                                || options->output_path != NULL)) {
        error("Option --check cannot be combined with -i or --output.\n");
        return false;
    }
    if (options->in_place && options->output_path != NULL) {
        error("Options -i and --output cannot be used together.\n");
        return false;
    }

    return true;
}

static bool
bib_output_is_input(char *input_path, int32 input_path_len,
                    char *output_path, int32 output_path_len) {
#if OS_UNIX
    struct stat input_stat;
    struct stat output_stat;
#endif

    if (STREQUAL(input_path, input_path_len, output_path, output_path_len)) {
        return true;
    }
#if OS_UNIX
    if (stat(input_path, &input_stat) == 0
            && stat(output_path, &output_stat) == 0
            && input_stat.st_dev == output_stat.st_dev
            && input_stat.st_ino == output_stat.st_ino) {
        return true;
    }
#endif
    return false;
}

static bool
bib_write_stdout(String *output) {
    if (fwrite64(output->data, 1, output->len, stdout) != output->len) {
        error("Could not write bibliography to standard output.\n");
        return false;
    }
    if (fflush(stdout) != 0) {
        error("Could not flush bibliography to standard output.\n");
        return false;
    }
    return true;
}

static void
bib_print_source_error(BibDocument *document, int32 offset,
                       char *message, char *filename, BibSpan key) {
    int32 line = 1;
    int32 column = 1;
    int32 content_start = utf8_has_bom(document->source, document->source_len)
                          ? BIB_UTF8_BOM_LEN
                          : 0;

    if (offset < 0) {
        offset = 0;
    }
    if (offset > document->source_len) {
        offset = document->source_len;
    }
    // The prefix before a byte-validation error is valid UTF-8. Scanner
    // offsets can also point inside a code point, so decode only complete
    // code points before the reported offset. Tabs occupy one column.
    for (int32 i = content_start; i < offset;) {
        uint32 rune;
        int32 step = utf8_decode_raw(document->source + i, &rune, offset - i);

        if (step <= 0) {
            break;
        }
        if (rune == '\n') {
            line += 1;
            column = 1;
        } else {
            column += 1;
        }
        i += step;
    }
    if (key.end > key.start && key.start >= 0
            && key.end <= document->source_len) {
        error2("%s:%d:%d: citation '%.*s': %s\n",
               filename, line, column, key.end - key.start,
               document->source + key.start, message);
    } else {
        error2("%s:%d:%d: %s\n", filename, line, column, message);
    }
    return;
}

static bool
bib_extract_dois(BibDocument *document, BibScan *scan, BibAst *ast,
                 char *filename, String *output) {
    String doi = {0};
    bool success = true;

    for (int32 i = 0; i < ARRAY_LEN(ast->entries); i += 1) {
        BibEntry *entry = &ast->entries[i];

        if (scan->sections[entry->section_index].kind != BIB_SECTION_ENTRY) {
            continue;
        }
        for (int32 j = 0; j < ARRAY_LEN(entry->fields); j += 1) {
            BibField *field = &entry->fields[j];
            BibValuePart *parts = field->value.parts;
            int32 start = 0;
            int32 end;

            if (!striqual2(document->source + field->name.start,
                           field->name.end - field->name.start, SL("doi"))) {
                continue;
            }
            str_clear(&doi);
            for (int32 k = 0; k < ARRAY_LEN(parts); k += 1) {
                BibSpan range = parts[k].range;

                if (parts[k].kind == BIB_VALUE_BARE) {
                    bib_print_source_error(document, range.start,
                                           "DOI requires literal value parts",
                                           filename, entry->key);
                    success = false;
                    goto cleanup;
                }
                STR_APPEND(&doi, document->source + range.start + 1,
                           range.end - range.start - 2);
            }
            end = doi.len;
            while (start < end && bib_is_space(doi.data[start])) {
                start += 1;
            }
            while (end > start && bib_is_space(doi.data[end - 1])) {
                end -= 1;
            }
            if (start == end) {
                continue;
            }
            for (int32 k = start; k < end; k += 1) {
                if (doi.data[k] == '\n' || doi.data[k] == '\r') {
                    bib_print_source_error(document, field->value.range.start,
                                           "DOI contains a line break",
                                           filename, entry->key);
                    success = false;
                    goto cleanup;
                }
            }
            STR_APPEND(output, doi.data + start, end - start);
            str_append_byte(output, '\n');
        }
    }

cleanup:
    str_free(&doi);
    return success;
}

int
main(int argc, char **argv) {
    BibOptions options = {0};
    BibDocument document = {0};
    BibScan scan = {0};
    BibAst ast = {0};
    String formatted = {0};
    BibFormatError diagnostic = {0};
    BibDedupDiagnostic dedup_diagnostic = {0};
    BibFieldOrder order = {0};
    BibFieldOrder entry_order = {0};
    bool success = false;
    bool needs_format = false;
    int32 entry_count = 0;

    if (!bib_parse_args(argc, argv, &options)) {
        goto cleanup;
    }
    if (options.show_help) {
        bib_print_usage();
        exit(EXIT_SUCCESS);
    }
    if (options.output_path != NULL
            && bib_output_is_input(options.input_path, options.input_path_len,
                                   options.output_path,
                                   options.output_path_len)) {
        error2("%s: Input and output must be different files.\n",
               options.input_path);
        goto cleanup;
    }

#if OS_UNIX
    if (options.in_place) {
        struct stat input_stat;

        if (lstat(options.input_path, &input_stat) == 0
                && (!S_ISREG(input_stat.st_mode)
                    || input_stat.st_nlink != 1)) {
            error2("%s: Refusing in-place formatting of a link or special "
                   "file.\n", options.input_path);
            goto cleanup;
        }
    }
#endif

    if (options.field_order
            && !bib_field_order_init(&order,
                                     options.field_order,
                                     options.field_order_len)) {
        error("Invalid field priority list. Use comma-separated names.\n");
        goto cleanup;
    }

    if (options.entry_order
            && !bib_field_order_init(&entry_order,
                                     options.entry_order,
                                     options.entry_order_len)) {
        error("Invalid entry sort list. Use comma-separated names.\n");
        goto cleanup;
    }

    document.source_len = read_entire_file(options.input_path,
                                           &document.source);
    if (document.source_len < 0) {
        error2("\n%s: Could not read input file: %s.\n",
               options.input_path, strerror(-document.source_len));
        document.source_len = 0;
        goto cleanup;
    }

    if (!bib_validate_input_bytes(&document, &diagnostic)) {
        char message[256];
        char *reason = diagnostic.message;
        int32 offset = diagnostic.offset;

        if (diagnostic.control_rune != 0) {
            SNPRINTF(message, "%s: U+%04X (byte offset %d).",
                              reason, diagnostic.control_rune, offset);
        } else {
            SNPRINTF(message, "%s (byte offset %d).", reason, offset);
        }
        bib_print_source_error(&document, offset, message,
                               options.input_path, (BibSpan){0});
        goto cleanup;
    }

    if (!bib_scan_document(&document, &scan)) {
        bib_print_source_error(&document, scan.error_offset, scan.message,
                               options.input_path, scan.error_key);
        goto cleanup;
    }

    if (!bib_validate_input_structure(&document, &scan, &diagnostic)) {
        bib_print_source_error(&document, diagnostic.offset, diagnostic.message,
                               options.input_path, (BibSpan){0});
        goto cleanup;
    }

    if (!bib_parse_document(&document, &scan, &ast)) {
        bib_print_source_error(&document, ast.error_offset, ast.message,
                               options.input_path, ast.error_key);
        goto cleanup;
    }

    if (options.extract_dois) {
        success = bib_extract_dois(&document, &scan, &ast, options.input_path,
                                   &formatted);
        if (success) {
            success = bib_write_stdout(&formatted);
        }
        goto cleanup;
    }

    for (int32 i = 0; i < ARRAY_LEN(scan.sections); i += 1) {
        if (scan.sections[i].kind == BIB_SECTION_ENTRY) {
            entry_count += 1;
        }
    }
    error2("Entries found in %s: %d\n", options.input_path, entry_count);

    if (!bib_format_document_dedup(&document, &scan, &ast, &order,
                                   &entry_order, &formatted, &diagnostic,
                                   &dedup_diagnostic)) {
        if (dedup_diagnostic.message) {
            String message = {0};

            str_append(&message,
                       dedup_diagnostic.message,
                       strlen32(dedup_diagnostic.message));
            if (dedup_diagnostic.field.end > dedup_diagnostic.field.start) {
                STR_APPEND(&message, ": ");
                str_append(&message,
                           document.source + dedup_diagnostic.field.start,
                           dedup_diagnostic.field.end
                           - dedup_diagnostic.field.start);
            }
            str_append_byte(&message, 0);
            bib_print_source_error(&document, dedup_diagnostic.offset,
                                   message.data, options.input_path,
                                   dedup_diagnostic.key);
            str_free(&message);
        } else if (diagnostic.message) {
            bib_print_source_error(&document, diagnostic.offset,
                                   diagnostic.message, options.input_path,
                                   (BibSpan){0});
        } else {
            error("Could not format bibliography.\n");
        }
        success = false;
    } else if (!bib_validate_output(&formatted, &order, &entry_order)) {
        success = false;
    } else if (options.check_only) {
        needs_format = document.source_len != formatted.len;
        if (!needs_format && formatted.len > 0) {
            needs_format =
                memcmp64(document.source, formatted.data, formatted.len) != 0;
        }
        success = true;
    } else if (options.in_place) {
        if (document.source_len == formatted.len
                && (formatted.len == 0
                    || memcmp64(document.source, formatted.data,
                                formatted.len) == 0)) {
            success = true;
        } else {
            success = bib_atomic_write(options.input_path,
                                       options.input_path_len,
                                       &formatted, &document, true);
        }
    } else if (options.output_path != NULL) {
        success = bib_atomic_write(options.output_path, options.output_path_len,
                                   &formatted, &document, false);
    } else {
        success = bib_write_stdout(&formatted);
    }
cleanup:
    str_free(&formatted);
    bib_field_order_free(&order);
    bib_field_order_free(&entry_order);

    bib_ast_free(&ast);
    bib_scan_free(&scan);
    free2(document.source, (document.source_len + 1)*SIZEOF(*document.source));
    // User errors are not internal invariant failures. In debugging builds,
    // fatal() deliberately traps instead of returning an ordinary status.
    if (!success) {
        exit(options.check_only ? 2 : EXIT_FAILURE);
    }
    exit(needs_format ? 1 : EXIT_SUCCESS);
}

#endif /* MAIN_C */
