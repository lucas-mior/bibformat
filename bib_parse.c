#if !defined(BIB_PARSE_C)
#define BIB_PARSE_C

#if !defined(TESTING_bib_parse)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_parse 1
  #else
  #define TESTING_bib_parse 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"

typedef struct BibParser {
    BibDocument *document;
    BibAst *ast;
    int32 pos;
    int32 end;
} BibParser;

static bool
bib_parse_fail(BibParser *parser, char *message) {
    parser->ast->message = message;
    parser->ast->error_offset = parser->pos;
    return false;
}

static bool
bib_is_space(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static bool
bib_is_identifier(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
           || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'
           || ch == ':' || ch == '.' || ch == '+';
}

static void
bib_parse_skip_space(BibParser *parser) {
    char *source = parser->document->source;

    while (parser->pos < parser->end) {
        if (bib_is_space(source[parser->pos])) {
            parser->pos += 1;
        } else if (source[parser->pos] == '%') {
            while (parser->pos < parser->end
                    && source[parser->pos] != '\n') {
                parser->pos += 1;
            }
        } else {
            break;
        }
    }
    return;
}

static bool
bib_parse_atom(BibParser *parser, BibValuePart *part) {
    char *source = parser->document->source;
    char ch = source[parser->pos];

    if (ch == '{' || ch == '"') {
        char opener = ch;
        int32 depth = 0;

        part->range.start = parser->pos;
        part->kind = opener == '{' ? BIB_VALUE_BRACED : BIB_VALUE_QUOTED;
        parser->pos += 1;
        while (parser->pos < parser->end) {
            ch = source[parser->pos];
            if (ch == '\\' && parser->pos + 1 < parser->end) {
                parser->pos += 2;
                continue;
            }
            if (ch == '{') {
                depth += 1;
            } else if (ch == '}' && depth > 0) {
                depth -= 1;
            } else if (depth == 0 && ((opener == '{' && ch == '}')
                                      || (opener == '"' && ch == '"'))) {
                parser->pos += 1;
                part->range.end = parser->pos;
                return true;
            } else if (ch == '}' && opener == '"') {
                return bib_parse_fail(parser,
                                      "Unmatched brace in quoted value");
            }
            parser->pos += 1;
        }
        return bib_parse_fail(parser, "Unterminated braced or quoted value");
    }
    if (!bib_is_identifier(ch)) {
        return bib_parse_fail(parser, "Expected BibTeX value");
    }
    part->range.start = parser->pos;
    part->kind = BIB_VALUE_BARE;
    while (parser->pos < parser->end
            && bib_is_identifier(source[parser->pos])) {
        parser->pos += 1;
    }
    part->range.end = parser->pos;
    return true;
}

static bool
bib_parse_value(BibParser *parser, BibValue *value) {
    char *source = parser->document->source;
    BibValuePart part = {0};

    bib_parse_skip_space(parser);
    value->range.start = parser->pos;
    if (parser->pos >= parser->end
            || !bib_parse_atom(parser, &part)) {
        return parser->ast->message != NULL ? false
                                            : bib_parse_fail(parser,
                                                             "Expected value");
    }
    ARRAY_PUSH(value->parts, part);

    while (true) {
        bib_parse_skip_space(parser);
        if (parser->pos >= parser->end || source[parser->pos] != '#') {
            break;
        }
        parser->pos += 1;
        bib_parse_skip_space(parser);
        if (parser->pos >= parser->end) {
            return bib_parse_fail(parser, "Expected value after '#'");
        }
        if (!bib_parse_atom(parser, &part)) {
            return false;
        }
        ARRAY_PUSH(value->parts, part);
    }
    value->range.end = part.range.end;
    return true;
}

static bool
bib_parse_field(BibParser *parser, BibField *field) {
    char *source = parser->document->source;

    bib_parse_skip_space(parser);
    field->range.start = parser->pos;
    field->name.start = parser->pos;
    while (parser->pos < parser->end
            && bib_is_identifier(source[parser->pos])) {
        parser->pos += 1;
    }
    field->name.end = parser->pos;
    if (field->name.end == field->name.start) {
        return bib_parse_fail(parser, "Expected field name");
    }
    bib_parse_skip_space(parser);
    if (parser->pos >= parser->end || source[parser->pos] != '=') {
        return bib_parse_fail(parser, "Expected '=' after field name");
    }
    parser->pos += 1;
    if (!bib_parse_value(parser, &field->value)) {
        return false;
    }
    field->range.end = field->value.range.end;
    return true;
}

static bool
bib_parse_regular(BibParser *parser, BibEntry *entry) {
    char *source = parser->document->source;

    bib_parse_skip_space(parser);
    entry->key.start = parser->pos;
    while (parser->pos < parser->end
            && source[parser->pos] != ',') {
        char ch = source[parser->pos];

        if (ch == '{' || ch == '}' || ch == '"' || ch == '(' || ch == ')'
                || ch == '=' || ch == '#' || ch == '%' || bib_is_space(ch)) {
            break;
        }
        parser->pos += 1;
    }
    entry->key.end = parser->pos;
    if (entry->key.start == entry->key.end) {
        return bib_parse_fail(parser, "Expected citation key");
    }
    bib_parse_skip_space(parser);
    if (parser->pos == parser->end) {
        return true;
    }
    if (source[parser->pos] != ',') {
        return bib_parse_fail(parser, "Expected ',' after citation key");
    }
    parser->pos += 1;

    while (true) {
        BibField field = {0};

        bib_parse_skip_space(parser);
        if (parser->pos == parser->end) {
            return true;
        }
        if (!bib_parse_field(parser, &field)) {
            ARRAY_FREE(field.value.parts);
            return false;
        }
        ARRAY_PUSH(entry->fields, field);
        bib_parse_skip_space(parser);
        if (parser->pos == parser->end) {
            return true;
        }
        if (source[parser->pos] != ',') {
            return bib_parse_fail(parser, "Expected ',' after field value");
        }
        parser->pos += 1;
    }
}

static bool
bib_parse_special(BibParser *parser, BibEntry *entry,
                  enum BibSectionKind kind) {
    char *source = parser->document->source;

    if (kind == BIB_SECTION_STRING) {
        BibField field = {0};

        if (!bib_parse_field(parser, &field)) {
            ARRAY_FREE(field.value.parts);
            return false;
        }
        ARRAY_PUSH(entry->fields, field);
    } else if (!bib_parse_value(parser, &entry->special_value)) {
        return false;
    }
    bib_parse_skip_space(parser);
    if (parser->pos < parser->end && source[parser->pos] == ',') {
        parser->pos += 1;
    }
    bib_parse_skip_space(parser);
    if (parser->pos != parser->end) {
        return bib_parse_fail(parser, "Unexpected text after special entry");
    }
    return true;
}

bool
bib_parse_document(BibDocument *document, BibScan *scan, BibAst *ast) {
    BibParser parser = {0};

    if (document == NULL || scan == NULL || ast == NULL
            || ARRAY_LEN(ast->entries) != 0) {
        return false;
    }
    ast->message = NULL;
    ast->error_offset = -1;
    ast->error_key = (BibSpan){0};
    parser.document = document;
    parser.ast = ast;

    for (int32 i = 0; i < ARRAY_LEN(scan->sections); i += 1) {
        BibSection *section = &scan->sections[i];
        BibEntry entry = {0};
        bool success;

        if (section->kind != BIB_SECTION_ENTRY
                && section->kind != BIB_SECTION_STRING
                && section->kind != BIB_SECTION_PREAMBLE) {
            continue;
        }
        entry.section_index = i;
        parser.pos = section->body.start;
        parser.end = section->body.end;

        if (section->kind == BIB_SECTION_ENTRY) {
            success = bib_parse_regular(&parser, &entry);
        } else {
            success = bib_parse_special(&parser, &entry, section->kind);
        }
        ARRAY_PUSH(ast->entries, entry);
        if (!success) {
            if (section->kind == BIB_SECTION_ENTRY) {
                ast->error_key = entry.key;
            }
            return false;
        }
    }
    return true;
}

void
bib_ast_free(BibAst *ast) {
    if (ast == NULL) {
        return;
    }
    for (int32 i = 0; i < ARRAY_LEN(ast->entries); i += 1) {
        BibEntry *entry = &ast->entries[i];

        for (int32 j = 0; j < ARRAY_LEN(entry->fields); j += 1) {
            ARRAY_FREE(entry->fields[j].value.parts);
        }
        ARRAY_FREE(entry->fields);
        ARRAY_FREE(entry->special_value.parts);
    }
    ARRAY_FREE(ast->entries);
    ast->message = NULL;
    ast->error_offset = -1;
    ast->error_key = (BibSpan){0};
    return;
}

#if TESTING_bib_parse
#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bib_tokenize.c"

int
main(void) {
    char source[] = "@book{x, title = {A {nested} title}, "
                    "month = jan # {uary}, year = 2026,}";
    BibDocument document = {source, SIZEOF(source) - 1};
    BibScan scan = {0};
    BibAst ast = {0};
    BibValuePart *part;

    ASSERT(bib_scan_document(&document, &scan));
    ASSERT(bib_parse_document(&document, &scan, &ast));
    ASSERT_EQ(ARRAY_LEN(ast.entries), 1);
    ASSERT_EQ(ARRAY_LEN(ast.entries[0].fields), 3);
    ASSERT_EQ(ARRAY_LEN(ast.entries[0].fields[1].value.parts), 2);
    ASSERT_EQ(ast.entries[0].key.end - ast.entries[0].key.start, 1);
    ASSERT(source[ast.entries[0].key.start] == 'x');
    part = ast.entries[0].fields[1].value.parts;
    ASSERT_EQ(part[0].kind, BIB_VALUE_BARE);
    ASSERT_EQ(part[0].range.end - part[0].range.start, 3);
    ASSERT(memcmp64(source + part[0].range.start, "jan", 3) == 0);
    ASSERT_EQ(part[1].kind, BIB_VALUE_BRACED);
    bib_ast_free(&ast);
    bib_scan_free(&scan);
    return 0;
}
#endif /* TESTING_bib_parse */

#endif /* BIB_PARSE_C */
