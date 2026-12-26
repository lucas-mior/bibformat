#if !defined(BIB_VALIDATE_C)
#define BIB_VALIDATE_C

#if !defined(TESTING_bib_validate)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_validate 1
  #else
  #define TESTING_bib_validate 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"

bool
bib_validate_input_bytes(BibDocument *document, BibFormatError *diagnostic) {
    char *source = document->source;
    int32 len = document->source_len;

    diagnostic->message = NULL;
    diagnostic->offset = 0;
    diagnostic->control_rune = 0;

    // Check the four-byte BOMs before the two-byte UTF-16 BOMs.
    if (BEGINS_WITH(source, len, "\377\376\000\000")) {
        diagnostic->message = "Unsupported encoding: UTF-32 LE; use UTF-8";
    } else if (BEGINS_WITH(source, len, "\000\000\376\377")) {
        diagnostic->message = "Unsupported encoding: UTF-32 BE; use UTF-8";
    } else if (BEGINS_WITH(source, len, "\377\376")) {
        diagnostic->message = "Unsupported encoding: UTF-16 LE; use UTF-8";
    } else if (BEGINS_WITH(source, len, "\376\377")) {
        diagnostic->message = "Unsupported encoding: UTF-16 BE; use UTF-8";
    }
    if (diagnostic->message != NULL) {
        return false;
    }
    if (!utf8_valid(source, len, &diagnostic->offset)) {
        diagnostic->message = "Invalid UTF-8 sequence";
        return false;
    }

    for (int32 i = 0; i < len;) {
        uint32 rune;
        int32 step = utf8_decode_raw(source + i, &rune, len - i);

        if (rune == 0) {
            diagnostic->message = "NUL byte; expected a UTF-8 text file";
        } else if ((rune < 0x20 && rune != '\t' && rune != '\n'
                    && rune != '\r') || BETWEEN(rune, 0x7F, 0x9F)) {
            diagnostic->message = "Unexpected control character in UTF-8 input";
            diagnostic->control_rune = rune;
        }
        if (diagnostic->message != NULL) {
            diagnostic->offset = i;
            return false;
        }

        i += step;
    }

    diagnostic->offset = -1;
    return true;
}

bool
bib_validate_input_structure(BibDocument *document, BibScan *scan,
                             BibFormatError *diagnostic) {
    int32 first_text = -1;

    diagnostic->message = NULL;
    diagnostic->offset = -1;
    diagnostic->control_rune = 0;

    for (int32 i = 0; i < ARRAY_LEN(scan->sections); i += 1) {
        BibSection *section = &scan->sections[i];

        if (section->kind == BIB_SECTION_ENTRY
                || section->kind == BIB_SECTION_STRING
                || section->kind == BIB_SECTION_PREAMBLE
                || section->kind == BIB_SECTION_AT_COMMENT) {
            return true;
        }

        if (section->kind != BIB_SECTION_TEXT || first_text >= 0) {
            continue;
        }

        // Outside explicit comments, only whitespace is allowed unless
        // the document contains a recognizable BibTeX construct.
        for (int32 j = section->range.start; j < section->range.end; j += 1) {
            if (!is_space(document->source[j])) {
                first_text = j;
                break;
            }
        }
    }
    if (first_text >= 0) {
        diagnostic->message =
            "Invalid BibTeX input: no recognizable bibliography entries, "
            "directives or comment-only content";
        diagnostic->offset = first_text;
        return false;
    }
    return true;
}

#if TESTING_bib_validate
#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bib_tokenize.c"
#include "bib_parse.c"
#include "bib_format.c"
#endif

static bool
bib_validate_output(String *output, BibFieldOrder *field_order,
                    BibFieldOrder *entry_order) {
    BibDocument document = {0};
    BibScan scan = {0};
    BibAst ast = {0};
    String repeated = {0};
    BibFormatError diagnostic = {0};
    bool success = false;

    if (output->len >= INT32_MAX) {
        error("Formatted bibliography exceeds the supported file size.\n");
        return false;
    }

    document.source = output->data;
    document.source_len = (int32)output->len;
    if (!bib_validate_input_bytes(&document, &diagnostic)) {
        if (diagnostic.control_rune != 0) {
            error2("Internal output validation failure at byte %d: "
                   "%s: U+%04X.\n",
                   diagnostic.offset, diagnostic.message,
                   diagnostic.control_rune);
        } else {
            error2("Internal output validation failure at byte %d: %s.\n",
                   diagnostic.offset, diagnostic.message);
        }
        goto cleanup;
    }

    if (!bib_scan_document(&document, &scan)) {
        error2("Internal output scanner failure at byte %d: %s\n",
               scan.error_offset, scan.message);
        goto cleanup;
    }
    if (!bib_validate_input_structure(&document, &scan, &diagnostic)) {
        error2("Internal output validation failure at byte %d: "
               "generated bibliography has no recognizable BibTeX content.\n",
               diagnostic.offset);
        goto cleanup;
    }
    if (!bib_parse_document(&document, &scan, &ast)) {
        error2("Internal output parser failure at byte %d: %s\n",
               ast.error_offset, ast.message);
        goto cleanup;
    }
    if (!bib_format_document_ordered(&document, &scan, &ast, field_order,
                                     entry_order, &repeated, &diagnostic)) {
        error2("Internal output formatting failure: %s\n",
               diagnostic.message ? diagnostic.message : "unknown reason");
        goto cleanup;
    }
    if (output->len != repeated.len
            || (output->len > 0 && memcmp64(output->data, repeated.data,
                                            output->len) != 0)) {
        error("Internal output validation failure: not idempotent.\n");
        goto cleanup;
    }
    success = true;
cleanup:
    str_free(&repeated);
    bib_ast_free(&ast);
    bib_scan_free(&scan);
    return success;
}

#if TESTING_bib_validate
int
main(void) {
    struct {
        char *source;
        int32 len;
        int32 offset;
        char *message;
    } cases[] = {
        {SL(""), -1, NULL},
        {SL("ASCII"), -1, NULL},
        {SL("a\t\n\r\n"), -1, NULL},
        {SL("a\303\247\303\243o"), -1, NULL},
        {SL("\344\270\255\346\226\207"), -1, NULL},
        {SL("\360\237\230\200"), -1, NULL},
        {SL("\357\277\275"), -1, NULL},
        {SL("\357\273\277"), -1, NULL},
        {SL("\000abc"), 0, "NUL byte; expected a UTF-8 text file"},
        {SL("a\000b"), 1, "NUL byte; expected a UTF-8 text file"},
        {SL("abc\000"), 3, "NUL byte; expected a UTF-8 text file"},
        {SL("a\200"), 1, "Invalid UTF-8 sequence"},
        {SL("a\302"), 1, "Invalid UTF-8 sequence"},
        {SL("a\342\202"), 1, "Invalid UTF-8 sequence"},
        {SL("a\360\237\230"), 1, "Invalid UTF-8 sequence"},
        {SL("a\300\200"), 1, "Invalid UTF-8 sequence"},
        {SL("a\355\240\200"), 1, "Invalid UTF-8 sequence"},
        {SL("a\364\220\200\200"), 1, "Invalid UTF-8 sequence"},
        {SL("a\342x\200"), 1, "Invalid UTF-8 sequence"},
        {SL("a\377"), 1, "Invalid UTF-8 sequence"},
        {SL("\377\376a\000"), 0, "Unsupported encoding: UTF-16 LE; use UTF-8"},
        {SL("\376\377\000a"), 0, "Unsupported encoding: UTF-16 BE; use UTF-8"},
        {SL("\377\376\000\000"), 0,
         "Unsupported encoding: UTF-32 LE; use UTF-8"},
        {SL("\000\000\376\377"), 0,
         "Unsupported encoding: UTF-32 BE; use UTF-8"},
        {SL("a\001"), 1, "Unexpected control character in UTF-8 input"},
        {SL("a\013"), 1, "Unexpected control character in UTF-8 input"},
        {SL("a\014"), 1, "Unexpected control character in UTF-8 input"},
        {SL("a\033"), 1, "Unexpected control character in UTF-8 input"},
        {SL("a\177"), 1, "Unexpected control character in UTF-8 input"},
        {SL("a\302\200"), 1, "Unexpected control character in UTF-8 input"},
        {SL("a\302\237"), 1, "Unexpected control character in UTF-8 input"},
        {SL("a\302\240"), -1, NULL},
        {SL("\303\251\033"), 2, "Unexpected control character in UTF-8 input"},
    };

    for (int32 i = 0; i < LENGTH(cases); i += 1) {
        BibDocument document = {cases[i].source, cases[i].len};
        BibFormatError diagnostic = {0};

        ASSERT(bib_validate_input_bytes(&document, &diagnostic)
               == (cases[i].message == NULL));
        ASSERT_EQ(diagnostic.offset, cases[i].offset);
        if (cases[i].message != NULL) {
            ASSERT(diagnostic.message != NULL);
            char *actual = diagnostic.message;
            char *expected = cases[i].message;

            ASSERT_EQ(actual, strlen32(actual), expected, strlen32(expected));
        } else {
            ASSERT(diagnostic.message == NULL);
        }
    }
    // Control-character diagnostics identify the exact Unicode code point.
    {
        struct {
            char *source;
            int32 len;
            uint32 rune;
        } control_cases[] = {
            {SL("\001"), 0x0001},
            {SL("\013"), 0x000B},
            {SL("\014"), 0x000C},
            {SL("\033"), 0x001B},
            {SL("\177"), 0x007F},
            {SL("\302\200"), 0x0080},
            {SL("\302\237"), 0x009F},
        };
        BibFormatError diagnostic = {0};
        BibDocument valid = {SL("")};
        BibDocument nul = {SL("\000")};
        BibDocument invalid = {SL("\303")};
        BibScan scan = {0};

        for (int32 i = 0; i < LENGTH(control_cases); i += 1) {
            BibDocument document = {
                control_cases[i].source, control_cases[i].len,
            };

            ASSERT(!bib_validate_input_bytes(&document, &diagnostic));
            ASSERT_EQ(diagnostic.control_rune, control_cases[i].rune);
            ASSERT_EQ(diagnostic.offset, 0);
            ASSERT(bib_validate_input_bytes(&valid, &diagnostic));
            ASSERT_EQ(diagnostic.control_rune, 0u);
            ASSERT(!bib_validate_input_bytes(&document, &diagnostic));
            ASSERT(!bib_validate_input_bytes(&nul, &diagnostic));
            ASSERT_EQ(diagnostic.control_rune, 0u);
            ASSERT(!bib_validate_input_bytes(&document, &diagnostic));
            ASSERT(!bib_validate_input_bytes(&invalid, &diagnostic));
            ASSERT_EQ(diagnostic.control_rune, 0u);
            ASSERT(!bib_validate_input_bytes(&document, &diagnostic));
            ASSERT(bib_validate_input_structure(&valid, &scan, &diagnostic));
            ASSERT_EQ(diagnostic.control_rune, 0u);
        }
    }
    // The input length, not a terminating NUL, bounds the validator.
    {
        char source[] = {'a', 'b'};
        BibDocument document = {source, LENGTH(source)};
        BibFormatError diagnostic = {0};

        ASSERT(bib_validate_input_bytes(&document, &diagnostic));
    }
    // Place each bounded buffer at the end of the array so that an
    // out-of-bounds read at its end is detectable with AddressSanitizer.
    {
        char buffer[64];
        BibFormatError diagnostic = {0};

        rand_int_seed(20261125);
        for (int32 i = 0; i < 4096; i += 1) {
            int32 len = rand_int_range(LENGTH(buffer) + 1);
            char *source = buffer + LENGTH(buffer) - len;
            BibDocument document = {source, len};

            for (int32 j = 0; j < len; j += 1) {
                source[j] = (char)rand_int_range(256);
            }
            if (bib_validate_input_bytes(&document, &diagnostic)) {
                ASSERT_EQ(diagnostic.offset, -1);
                ASSERT(diagnostic.message == NULL);
                ASSERT_EQ(diagnostic.control_rune, 0u);
            } else {
                ASSERT(diagnostic.message != NULL);
                ASSERT_BETWEEN(diagnostic.offset, 0, len - 1);
            }
        }
        // Random printable prefixes exercise known valid and invalid
        // inputs, including each truncated length of a four-byte rune.
        for (int32 i = 0; i < 4096; i += 1) {
            char rune[] = "\360\237\230\200";
            int32 prefix = rand_int_range(LENGTH(buffer) - 3);
            int32 suffix = rand_int_range(5);
            int32 len = prefix + suffix;
            char *source = buffer + LENGTH(buffer) - len;
            BibDocument document = {source, len};

            for (int32 j = 0; j < prefix; j += 1) {
                source[j] = (char)(' ' + rand_int_range(95));
            }
            for (int32 j = 0; j < suffix; j += 1) {
                source[prefix + j] = rune[j];
            }
            if (suffix == 0 || suffix == 4) {
                ASSERT(bib_validate_input_bytes(&document, &diagnostic));
                ASSERT_EQ(diagnostic.offset, -1);
                ASSERT(diagnostic.message == NULL);
            } else {
                ASSERT(!bib_validate_input_bytes(&document, &diagnostic));
                ASSERT_EQ(diagnostic.offset, prefix);
                ASSERT_EQ(diagnostic.message, strlen32(diagnostic.message),
                          "Invalid UTF-8 sequence");
            }
            if (len > 0) {
                int32 offset = rand_int_range(len);

                for (int32 j = prefix; j < len; j += 1) {
                    source[j] = 'a';
                }
                source[offset] = 0;
                ASSERT(!bib_validate_input_bytes(&document, &diagnostic));
                ASSERT_EQ(diagnostic.offset, offset);
                ASSERT_EQ(diagnostic.message, strlen32(diagnostic.message),
                          "NUL byte; expected a UTF-8 text file");
            }
        }
    }
    // The structural validator consumes a successful scan, not raw headers.
    {
        struct {
            char *source;
            int32 len;
            int32 offset;
        } structure_cases[] = {
            {SL(""), -1},
            {SL(" \t\r\n\n"), -1},
            {SL("% heading"), -1},
            {SL(" \t% heading\r\n\n  % next\n"), -1},
            {SL("% @article{unfinished\n"), -1},
            {SL("@comment{Notes}"), -1},
            {SL("@string{journal = \"Energy\"}"), -1},
            {SL("@preamble{\"Example\"}"), -1},
            {SL("@customtype{example}"), -1},
            {SL("Before\n@book{x}\nAfter\n"), -1},
            {SL("Text 85%\n@book{x}"), -1},
            {SL("\357\273\277"), -1},
            {SL("\357\273\277 \t% heading\n"), -1},
            {SL("Plain text"), 0},
            {SL(" \t\nPlain text"), 3},
            {SL("{\"key\": 1}"), 0},
            {SL("<xml/>"), 0},
            {SL("int main(void) { return 0; }"), 0},
            {SL("Efficiency is 85%."), 0},
            {SL("user@example.com"), 0},
            {SL("text\n% comment\n"), 0},
            {SL("% comment\r\n  text"), 13},
            {SL("% comment\n  text\n% another"), 12},
            {SL("\357\273\277text"), 3},
            {SL("\n  \303\251"), 3},
        };
        char message[] =
            "Invalid BibTeX input: no recognizable bibliography entries, "
            "directives or comment-only content";

        for (int32 i = 0; i < LENGTH(structure_cases); i += 1) {
            BibDocument document = {
                structure_cases[i].source, structure_cases[i].len,
            };
            BibScan scan = {0};
            BibFormatError diagnostic = {0};
            int32 expected = structure_cases[i].offset;

            ASSERT(bib_validate_input_bytes(&document, &diagnostic));
            ASSERT(bib_scan_document(&document, &scan));
            ASSERT(bib_validate_input_structure(&document, &scan, &diagnostic)
                   == (expected < 0));
            ASSERT_EQ(diagnostic.offset, expected);
            if (expected < 0) {
                ASSERT(diagnostic.message == NULL);
            } else {
                char *actual = diagnostic.message;

                ASSERT(actual != NULL);
                ASSERT_EQ(actual, strlen32(actual),
                          message, LENGTH(message) - 1);
            }
            bib_scan_free(&scan);
        }
    }
    // Generated output must satisfy the same acceptance rules as input,
    // as well as the pre-existing syntax and idempotence requirements.
    {
        struct {
            char *source;
            int32 len;
            bool valid;
        } output_cases[] = {
            {SL(""), true},
            {SL("\n"), true},
            {SL("% heading\n"), true},
            {SL("\357\273\277"), true},
            {SL("\357\273\277% heading\n"), true},
            {SL("@comment{Notes}\n"), true},
            {SL("@book{x}\n"), true},
            {SL("Before\n@book{x}\nAfter\n"), true},
            {SL("% a\303\247\303\243o\n"), true},
            {SL("@book{x}\n\000"), false},
            {SL("% comment\n\303"), false},
            {SL("% comment\033\n"), false},
            {SL("% comment\302\237\n"), false},
            {SL("\377\376a\000"), false},
            {SL("Plain text\n"), false},
            {SL("Text 85%.\n"), false},
            {SL("\357\273\277Plain text\n"), false},
            {SL("@book{x"), false},
            {SL("@book{x, title}"), false},
            {SL("@BOOK{x}\n"), false},
        };
        BibFieldOrder order = {0};
        BibFieldOrder entry_order = {0};
        String empty = {0};

        ASSERT(bib_validate_output(&empty, &order, &entry_order));
        for (int32 i = 0; i < LENGTH(output_cases); i += 1) {
            String output = {
                output_cases[i].source, output_cases[i].len, 0,
            };

            ASSERT_EQ(bib_validate_output(&output, &order, &entry_order),
                      output_cases[i].valid);
        }
    }
    return 0;
}
#endif /* TESTING_bib_validate */

#endif /* BIB_VALIDATE_C */
