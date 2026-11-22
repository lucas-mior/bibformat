#if !defined(MAIN_C)
#define MAIN_C

#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bibformat.h"
#include "bib_tokenize.c"
#include "bib_parse.c"
#include "bib_format.c"

static void
bib_print_usage(void) {
    fmt_printf("Usage: bibformat [-i | --output FILE] INPUT.bib\n"
               "       bibformat --help\n"
               "\n"
               "Options:\n"
               "  -i                 Change INPUT.bib in place.\n"
               "  -o, --output FILE  Write to FILE or stdout by default.\n"
               "      --field-order LIST  Field priority, comma separated.\n");
    fmt_printf("                          Use 'none' to preserve field order.\n"
               "      --sort-by LIST     Entry keys: key, or field names.\n"
               "                          Use none to preserve entry order.\n");
    fmt_printf("  -h, --help         Show this help.\n"
               "\n"
               "Entries sort between comments and special entries.\n");
    return;
}

static bool
bib_parse_args(int32 argc, char **argv, BibOptions *options) {
    bool options_ended = false;

    for (int32 i = 1; i < argc; i += 1) {
        char *arg = argv[i];

        if (!options_ended && strequal(arg, "--")) {
            options_ended = true;
            continue;
        }
        if (!options_ended && (strequal(arg, "-h")
                               || strequal(arg, "--help"))) {
            options->show_help = true;
            return true;
        }
        if (!options_ended && strequal(arg, "-i")) {
            options->in_place = true;
            continue;
        }
        if (!options_ended && (strequal(arg, "-o")
                               || strequal(arg, "--output"))) {
            if (options->output_path != NULL || i + 1 >= argc) {
                error("Option %s requires one output filename.\n", arg);
                return false;
            }
            i += 1;
            options->output_path = argv[i];
            if (options->output_path[0] == '\0') {
                error("Output filename must not be empty.\n");
                return false;
            }
            continue;
        }
        if (!options_ended && strequal(arg, "--field-order")) {
            if (options->field_order != NULL || i + 1 >= argc) {
                error("Option %s requires one priority list.\n", arg);
                return false;
            }
            i += 1;
            options->field_order = argv[i];
            continue;
        }
        if (!options_ended && strequal(arg, "--sort-by")) {
            if (options->entry_order != NULL || i + 1 >= argc) {
                error("Option %s requires one sort list.\n", arg);
                return false;
            }
            i += 1;
            options->entry_order = argv[i];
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
    }

    if (options->input_path == NULL || options->input_path[0] == '\0') {
        error("Missing input .bib filename.\n");
        return false;
    }
    if (options->in_place && options->output_path != NULL) {
        error("Options -i and --output cannot be used together.\n");
        return false;
    }
    return true;
}

static bool
bib_output_is_input(char *input_path, char *output_path) {
#if OS_UNIX
    struct stat input_stat;
    struct stat output_stat;
#endif

    if (strequal(input_path, output_path)) {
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
                       char *message, char *filename) {
    int32 line = 1;
    int32 column = 1;

    for (int32 i = 0; i < offset; i += 1) {
        if (document->source[i] == '\n') {
            line += 1;
            column = 1;
        } else {
            column += 1;
        }
    }
    error2("%s:%d:%d: %s\n", filename, line, column, message);
    return;
}

int
main(int argc, char **argv) {
    BibOptions options = {0};
    BibDocument document = {0};
    BibScan scan = {0};
    BibAst ast = {0};
    String formatted = {0};
    BibFormatError diagnostic = {0};
    BibFieldOrder order = {0};
    BibFieldOrder entry_order = {0};
    bool success;

    if (!bib_parse_args(argc, argv, &options)) {
        fatal(EXIT_FAILURE);
    }
    if (options.show_help) {
        bib_print_usage();
        exit(EXIT_SUCCESS);
    }
    if (options.output_path != NULL
            && bib_output_is_input(options.input_path, options.output_path)) {
        error("Input and output must be different files.\n");
        fatal(EXIT_FAILURE);
    }

    if (!bib_field_order_init(&order, options.field_order)) {
        bib_field_order_free(&order);
        error("Invalid field priority list. Use comma-separated names.\n");
        fatal(EXIT_FAILURE);
    }

    if (!bib_field_order_init(&entry_order,
                              options.entry_order ? options.entry_order
                                                  : "key")) {
        bib_field_order_free(&order);
        bib_field_order_free(&entry_order);
        error("Invalid entry sort list. Use comma-separated names.\n");
        fatal(EXIT_FAILURE);
    }

    document.source_len = read_entire_file(options.input_path,
                                           &document.source);
    if (document.source_len < 0) {
        bib_field_order_free(&order);
        bib_field_order_free(&entry_order);
        fatal(EXIT_FAILURE);
    }

    if (!bib_scan_document(&document, &scan)) {
        bib_print_source_error(&document, scan.error_offset, scan.message,
                               options.input_path);
        bib_scan_free(&scan);
        bib_field_order_free(&order);
        bib_field_order_free(&entry_order);
        free2(document.source,
              (document.source_len + 1)*SIZEOF(*document.source));
        fatal(EXIT_FAILURE);
    }

    if (!bib_parse_document(&document, &scan, &ast)) {
        bib_print_source_error(&document, ast.error_offset, ast.message,
                               options.input_path);
        bib_ast_free(&ast);
        bib_scan_free(&scan);
        bib_field_order_free(&order);
        bib_field_order_free(&entry_order);
        free2(document.source,
              (document.source_len + 1)*SIZEOF(*document.source));
        fatal(EXIT_FAILURE);
    }

    if (!bib_format_document_ordered(&document, &scan, &ast, &order,
                                     &entry_order, &formatted, &diagnostic)) {
        if (diagnostic.message) {
            bib_print_source_error(&document, diagnostic.offset,
                                   diagnostic.message, options.input_path);
        } else {
            error("Could not format bibliography.\n");
        }
        success = false;
    } else if (options.in_place) {
        success = write_entire_file(options.input_path, formatted.data,
                                    formatted.len) >= 0;
    } else if (options.output_path != NULL) {
        success = write_entire_file(options.output_path, formatted.data,
                                    formatted.len) >= 0;
    } else {
        success = bib_write_stdout(&formatted);
    }
    str_free(&formatted);
    bib_field_order_free(&order);
    bib_field_order_free(&entry_order);

    bib_ast_free(&ast);
    bib_scan_free(&scan);
    free2(document.source, (document.source_len + 1)*SIZEOF(*document.source));
    if (!success) {
        fatal(EXIT_FAILURE);
    }
    exit(EXIT_SUCCESS);
}

#endif /* MAIN_C */
