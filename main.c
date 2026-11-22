#if !defined(MAIN_C)
#define MAIN_C

#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bibformat.h"

static void
bib_print_usage(void) {
    fmt_printf("Usage: bibformat [--output FILE] INPUT.bib\n"
               "       bibformat --help\n"
               "\n"
               "Options:\n"
               "  -o, --output FILE  Write to FILE or stdout by default.\n"
               "  -h, --help         Show this help.\n"
               "\n"
               "Stage 1 copies the input unchanged; formatting is not yet "
               "implemented.\n");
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
bib_write_stdout(BibDocument *document) {
    if (fwrite64(document->source, 1, document->source_len, stdout)
            != document->source_len) {
        error("Could not write bibliography to standard output.\n");
        return false;
    }
    if (fflush(stdout) != 0) {
        error("Could not flush bibliography to standard output.\n");
        return false;
    }
    return true;
}

int
main(int argc, char **argv) {
    BibOptions options = {0};
    BibDocument document = {0};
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

    document.source_len = read_entire_file(options.input_path,
                                           &document.source);
    if (document.source_len < 0) {
        fatal(EXIT_FAILURE);
    }

    if (options.output_path != NULL) {
        success = write_entire_file(options.output_path, document.source,
                                    document.source_len) >= 0;
    } else {
        success = bib_write_stdout(&document);
    }

    free2(document.source, (document.source_len + 1)*SIZEOF(*document.source));
    if (!success) {
        fatal(EXIT_FAILURE);
    }
    exit(EXIT_SUCCESS);
}

#endif /* MAIN_C */
