#if !defined(BIB_TOKENIZE_C)
#define BIB_TOKENIZE_C

#if !defined(TESTING_bib_tokenize)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_tokenize 1
  #else
  #define TESTING_bib_tokenize 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"

static void
bib_add_section(BibScan *scan, enum BibSectionKind kind,
                int32 start, int32 end) {
    BibSection section = {0};

    if (start == end) {
        return;
    }

    section.range = (BibSpan){start, end};

    section.kind = kind;
    ARRAY_PUSH(scan->sections, section);
    return;
}

static bool
bib_scan_header(BibDocument *document, int32 start,
                BibSection *section, int32 *body_start) {
    char *source = document->source;
    int32 len = document->source_len;
    int32 pos = start + 1;
    char *type;
    int32 type_len;

    if (pos >= len || !is_alpha(source[pos])) {
        return false;
    }

    section->type.start = pos;
    while (pos < len) {
        char ch = source[pos];
        if (!is_alnum(ch) && ch != '_' && ch != '-') {
            break;
        }
        pos += 1;
    }

    section->type.end = pos;
    while (pos < len && (source[pos] == ' ' || source[pos] == '\t'
                         || source[pos] == '\r' || source[pos] == '\n')) {
        pos += 1;
    }
    if (pos >= len || (source[pos] != '{' && source[pos] != '(')) {
        return false;
    }

    section->range.start = start;
    section->opener = source[pos];
    section->body.start = pos + 1;
    type = source + section->type.start;
    type_len = section->type.end - section->type.start;

    if (striqual2(type, type_len, SL("string"))) {
        section->kind = BIB_SECTION_STRING;
    } else if (striqual2(type, type_len, SL("preamble"))) {
        section->kind = BIB_SECTION_PREAMBLE;
    } else if (striqual2(type, type_len, SL("comment"))) {
        section->kind = BIB_SECTION_AT_COMMENT;
    } else {
        section->kind = BIB_SECTION_ENTRY;
    }

    *body_start = pos + 1;
    return true;
}

static bool
bib_scan_line_start(char *source, int32 pos, int32 content_start) {
    while (pos > content_start && source[pos - 1] != '\n') {
        pos -= 1;
        if (source[pos] != ' ' && source[pos] != '\t'
                && source[pos] != '\r') {
            return false;
        }
    }
    return true;
}

static int32
bib_scan_header_error_offset(BibDocument *document, int32 start) {
    char *source = document->source;
    int32 pos = start + 1;

    while (pos < document->source_len) {
        char ch = source[pos];

        if (!is_alnum(ch) && ch != '_' && ch != '-') {
            break;
        }
        pos += 1;
    }
    while (pos < document->source_len) {
        char ch = source[pos];

        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
            break;
        }
        pos += 1;
    }
    return pos;
}

static bool
bib_scan_entry(BibDocument *document, BibScan *scan,
               BibSection *section, int32 body_start) {
    char *source = document->source;
    int32 len = document->source_len;
    int32 *braces = NULL;
    int32 quote_depth = 0;
    int32 quote_start = -1;
    int32 quote_brace_start = -1;
    bool quoted = false;

    if (section->opener == '{') {
        ARRAY_PUSH(braces, body_start - 1);
    }
    for (int32 i = body_start; i < len; i += 1) {
        char ch = source[i];

        if (ch == '\\') {
            if (i + 1 < len) {
                i += 1;
            }
            continue;
        }
        if (quoted) {
            if (ch == '{') {
                quote_depth += 1;
                quote_brace_start = i;
            } else if (ch == '}' && quote_depth > 0) {
                quote_depth -= 1;
            } else if (ch == '"' && quote_depth == 0) {
                quoted = false;
            }
            continue;
        }
        if (ch == '"' && section->kind != BIB_SECTION_AT_COMMENT
                && ARRAY_LEN(braces)
                   == (section->opener == '{' ? 1 : 0)) {
            quoted = true;
            quote_start = i;
            continue;
        }
        if (ch == '{') {
            ARRAY_PUSH(braces, i);
        } else if (ch == '}') {
            if (ARRAY_LEN(braces) == 0) {
                scan->message = "Unexpected closing brace in BibTeX entry";
                scan->error_offset = i;
                goto failure;
            }
            ARRAY_SET_COUNT(braces, ARRAY_LEN(braces) - 1);
            if (section->opener == '{' && ARRAY_LEN(braces) == 0) {
                section->body.end = i;
                section->range.end = i + 1;
                goto complete;
            }
        } else if (ch == ')' && section->opener == '('
                   && ARRAY_LEN(braces) == 0) {
            section->body.end = i;
            section->range.end = i + 1;
            goto complete;
        }
    }
    if (quoted) {
        scan->message = "Unterminated quoted BibTeX value";
        scan->error_offset = quote_depth > 0 ? quote_brace_start : quote_start;
    } else {
        if (ARRAY_LEN(braces) > (section->opener == '{' ? 1 : 0)) {
            scan->message = "Unterminated braced BibTeX value";
        } else {
            scan->message = "Unterminated BibTeX entry";
        }
        scan->error_offset = ARRAY_LEN(braces) > 0
                             ? braces[ARRAY_LEN(braces) - 1]
                             : body_start - 1;
    }
failure:
    if (section->kind == BIB_SECTION_ENTRY) {
        int32 pos = section->body.start;

        while (pos < len) {
            if (source[pos] == ' ' || source[pos] == '\t'
                    || source[pos] == '\r' || source[pos] == '\n') {
                pos += 1;
            } else if (source[pos] == '%') {
                while (pos < len && source[pos] != '\n') {
                    pos += 1;
                }
            } else {
                break;
            }
        }
        scan->error_key.start = pos;
        while (pos < len) {
            char ch = source[pos];

            if (ch == ',' || ch == '{' || ch == '}' || ch == '"'
                    || ch == '(' || ch == ')' || ch == '=' || ch == '#'
                    || ch == '%' || ch == ' ' || ch == '\t'
                    || ch == '\r' || ch == '\n') {
                break;
            }
            pos += 1;
        }
        scan->error_key.end = pos;
    }
    ARRAY_FREE(braces);
    return false;
complete:
    for (int32 i = section->range.end; i < len; i += 1) {
        char ch = source[i];

        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            continue;
        }
        if (ch == '}') {
            scan->message = "Unexpected closing brace after BibTeX entry";
            scan->error_offset = i;
            goto failure;
        }
        break;
    }
    ARRAY_FREE(braces);
    return true;
}

bool
bib_scan_document(BibDocument *document, BibScan *scan) {
    char *source;
    int32 len;
    int32 content_start;
    int32 text_start;
    int32 pos;

    if (document == NULL || scan == NULL || document->source_len < 0
            || (document->source_len > 0 && document->source == NULL)) {
        return false;
    }
    if (ARRAY_LEN(scan->sections) != 0) {
        return false;
    }

    scan->message = NULL;
    scan->error_offset = -1;
    scan->error_key = (BibSpan){0};

    source = document->source;
    len = document->source_len;
    content_start = utf8_has_bom(source, len) ? BIB_UTF8_BOM_LEN : 0;
    text_start = content_start;
    pos = content_start;

    while (pos < len) {
        if (source[pos] == '%') {
            bib_add_section(scan, BIB_SECTION_TEXT, text_start, pos);
            text_start = pos;
            while (pos < len && source[pos] != '\n') {
                pos += 1;
            }
            if (pos < len) {
                pos += 1;
            }
            bib_add_section(scan, BIB_SECTION_COMMENT, text_start, pos);
            text_start = pos;
            continue;
        }
        if (source[pos] == '@') {
            BibSection section = {0};
            int32 body_start;

            if (bib_scan_header(document, pos, &section, &body_start)) {
                if (!bib_scan_entry(document, scan, &section, body_start)) {
                    return false;
                }

                bib_add_section(scan, BIB_SECTION_TEXT, text_start, pos);
                ARRAY_PUSH(scan->sections, section);
                pos = section.range.end;
                text_start = pos;
                continue;
            }
            if (bib_scan_line_start(source, pos, content_start)
                    && pos + 1 < len
                    && (is_alpha(source[pos + 1])
                        || source[pos + 1] == '{'
                        || source[pos + 1] == '(')) {
                if (is_alpha(source[pos + 1])) {
                    scan->message =
                        "Expected '{' or '(' after BibTeX entry type";
                    scan->error_offset =
                        bib_scan_header_error_offset(document, pos);
                } else {
                    scan->message = "Expected entry type after '@'";
                    scan->error_offset = pos + 1;
                }
                return false;
            }
        }
        pos += 1;
    }

    bib_add_section(scan, BIB_SECTION_TEXT, text_start, len);
    return true;
}

void
bib_scan_free(BibScan *scan) {
    if (scan == NULL) {
        return;
    }

    ARRAY_FREE(scan->sections);
    scan->message = NULL;
    scan->error_offset = -1;
    scan->error_key = (BibSpan){0};

    return;
}

#if TESTING_bib_tokenize
#define CBASE_IMPLEMENT 1
#include "cbase.h"

int
main(void) {
    char input[] = "% heading\n@article{x, title={Nested {value}}}\n";
    char special[] = "@STRING{x={a}} @preAMble{\"b\"} @Comment{a \" b}";
    char invalid[] = "@article{x, title={unfinished}";
    BibDocument document = {input, SIZEOF(input) - 1};
    BibScan scan = {0};

    ASSERT(bib_scan_document(&document, &scan));
    ASSERT_EQ(ARRAY_LEN(scan.sections), 3);
    ASSERT_EQ(scan.sections[0].kind, BIB_SECTION_COMMENT);
    ASSERT_EQ(scan.sections[1].kind, BIB_SECTION_ENTRY);
    ASSERT_EQ(scan.sections[1].range.start, 10);
    ASSERT_EQ(scan.sections[2].kind, BIB_SECTION_TEXT);
    bib_scan_free(&scan);

    document = (BibDocument){special, SIZEOF(special) - 1};
    ASSERT(bib_scan_document(&document, &scan));
    ASSERT_EQ(ARRAY_LEN(scan.sections), 5);
    ASSERT_EQ(scan.sections[0].kind, BIB_SECTION_STRING);
    ASSERT_EQ(scan.sections[2].kind, BIB_SECTION_PREAMBLE);
    ASSERT_EQ(scan.sections[4].kind, BIB_SECTION_AT_COMMENT);
    bib_scan_free(&scan);

    document = (BibDocument){invalid, SIZEOF(invalid) - 1};
    ASSERT(!bib_scan_document(&document, &scan));
    ASSERT(scan.message != NULL);
    bib_scan_free(&scan);

    {
        char bom_input[] = "\357\273\277% heading\n@book{x}";
        char bom_only[] = "\357\273\277";
        char bom_invalid[] = "\357\273\277  @article";

        document = (BibDocument){bom_input, LENGTH(bom_input) - 1};
        ASSERT(bib_scan_document(&document, &scan));
        ASSERT_EQ(ARRAY_LEN(scan.sections), 2);
        ASSERT_EQ(scan.sections[0].kind, BIB_SECTION_COMMENT);
        ASSERT_EQ(scan.sections[0].range.start, BIB_UTF8_BOM_LEN);
        ASSERT_EQ(scan.sections[1].range.start, 13);
        ASSERT_EQ(scan.sections[1].range.end, document.source_len);
        bib_scan_free(&scan);

        document = (BibDocument){bom_only, LENGTH(bom_only) - 1};
        ASSERT(bib_scan_document(&document, &scan));
        ASSERT_EQ(ARRAY_LEN(scan.sections), 0);
        bib_scan_free(&scan);

        document = (BibDocument){bom_invalid, LENGTH(bom_invalid) - 1};
        ASSERT(!bib_scan_document(&document, &scan));
        ASSERT_EQ(scan.error_offset, document.source_len);
        bib_scan_free(&scan);
    }
    return 0;
}
#endif /* TESTING_bib_tokenize */

#endif /* BIB_TOKENIZE_C */
