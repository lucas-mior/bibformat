#if !defined(BIB_FORMAT_C)
#define BIB_FORMAT_C

#if !defined(TESTING_bib_format)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_format 1
  #else
  #define TESTING_bib_format 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"
#include "bib_escape.c"
#include "bib_wrap.c"
#include "bib_sort.c"
#include "bib_comment.c"

static void
bib_write_span(String *output, BibDocument *document, BibSpan span) {
    str_append(output, document->source + span.start, span.end - span.start);
    return;
}

static void
bib_write_lower_span(String *output, BibDocument *document, BibSpan span) {
    char *source = document->source;

    for (int32 i = span.start; i < span.end; i += 1) {
        char ch = source[i];

        ch = ascii_to_lower(ch);
        str_append_byte(output, ch);
    }
    return;
}

static bool
bib_gap_has_comment(BibDocument *document, int32 start, int32 end) {
    for (int32 i = start; i < end; i += 1) {
        if (document->source[i] == '%') {
            return true;
        }
    }
    return false;
}

static bool
bib_write_comment_gap(String *output, BibDocument *document, BibSpan gap,
                      BibFormatError *diagnostic) {
    int32 start = gap.start;
    int32 pos = start;

    while (pos < gap.end) {
        if (document->source[pos] != '%') {
            pos += 1;
            continue;
        }
        bib_write_span(output, document, (BibSpan){start, pos});
        start = pos;
        while (pos < gap.end && document->source[pos] != '\n'
                && document->source[pos] != '\r') {
            pos += 1;
        }
        if (pos < gap.end && document->source[pos] == '\r') {
            pos += 1;
        }
        if (pos < gap.end && document->source[pos] == '\n') {
            pos += 1;
        }
        if (!bib_comment_write(output, document, (BibSpan){start, pos},
                               2, diagnostic)) {
            return false;
        }
        start = pos;
    }
    bib_write_span(output, document, (BibSpan){start, pos});
    return true;
}

static bool
bib_write_field(String *output, BibDocument *document, BibField *field,
                BibFormatError *diagnostic) {
    String preview = {0};
    BibFormatError preview_diagnostic = {0};
    int32 value_column;
    bool fits;
    bool single_line;
    int32 name_len = field->name.end - field->name.start;
    bool escape_percent = !bib_escape_is_url(document, field->name);
    bool has_comment = bib_gap_has_comment(document, field->name.end,
                                           field->value.range.start);

    for (int32 i = 1; i < ARRAY_LEN(field->value.parts); i += 1) {
        BibValuePart *previous = &field->value.parts[i - 1];
        BibValuePart *next = &field->value.parts[i];

        if (bib_gap_has_comment(document, previous->range.end,
                                next->range.start)) {
            has_comment = true;
        }
    }
    if (has_comment) {
        BibSpan gap = {field->name.end, field->value.range.start};
        int32 pos = gap.end;

        STR_APPEND(output, "  ");
        if (bib_gap_has_comment(document, gap.start, gap.end)) {
            bib_write_span(output, document,
                           (BibSpan){field->range.start, gap.start});
            if (!bib_write_comment_gap(output, document, gap, diagnostic)) {
                return false;
            }
        } else {
            bib_write_lower_span(output, document, field->name);
            STR_APPEND(output, " = ");
        }
        for (int32 i = 1; i < ARRAY_LEN(field->value.parts); i += 1) {
            BibValuePart *previous = &field->value.parts[i - 1];
            BibValuePart *next = &field->value.parts[i];

            gap = (BibSpan){previous->range.end, next->range.start};
            bib_write_span(output, document, (BibSpan){pos, gap.start});
            if (!bib_write_comment_gap(output, document, gap, diagnostic)) {
                return false;
            }
            pos = gap.end;
        }
        bib_write_span(output, document, (BibSpan){pos, field->range.end});
        str_append_byte(output, ',');
        return true;
    }

    STR_APPEND(output, "  ");
    bib_write_lower_span(output, document, field->name);
    str_append_byte(output, ' ');
    value_column = 2 + name_len + 3;
    fits = bib_wrap_value(&preview, document, &field->value,
                          value_column, 1, escape_percent, false,
                          &preview_diagnostic);
    single_line = fits;

    for (int32 i = 0; i < preview.len; i += 1) {
        if (preview.data[i] == '\n') {
            single_line = false;
            break;
        }
    }

    if (single_line) {
        STR_APPEND(output, "= ");
        str_append(output, preview.data, preview.len);
    } else {
        STR_APPEND(output, "=\n    ");
        if (!bib_wrap_value(output, document, &field->value,
                            4, 1, escape_percent, true, diagnostic)) {
            str_free(&preview);
            return false;
        }
    }
    str_free(&preview);
    str_append_byte(output, ',');
    return true;
}

static bool
bib_write_comments(String *output, BibDocument *document, BibSpan *comments,
                   BibFormatError *diagnostic) {
    for (int32 i = 0; i < ARRAY_LEN(comments); i += 1) {
        STR_APPEND(output, "  ");
        if (!bib_comment_write(output, document, comments[i], 2, diagnostic)) {
            return false;
        }
        str_append_byte(output, '\n');
    }
    return true;
}

static bool
bib_write_regular(String *output, BibDocument *document,
                  BibSection *section, BibEntry *entry,
                  BibFieldOrder *order, BibFormatError *diagnostic) {
    BibSortedEntry sorted = {0};
    bool success = true;

    if (ARRAY_LEN(entry->fields) == 0
            && bib_gap_has_comment(document, entry->key.end,
                                   section->body.end)) {
        bib_write_span(output, document, section->range);
        return true;
    }

    str_append_byte(output, '@');
    bib_write_lower_span(output, document, section->type);
    str_append_byte(output, '{');
    bib_write_span(output, document, entry->key);
    if (ARRAY_LEN(entry->fields) == 0) {
        str_append_byte(output, '}');
        return true;
    }

    bib_sorted_entry_init(document, section, entry, order, &sorted);
    STR_APPEND(output, ",\n");
    for (int32 i = 0; i < ARRAY_LEN(sorted.fields); i += 1) {
        BibSortedField *item = &sorted.fields[i];

        if (!bib_write_comments(output, document, item->before, diagnostic)) {
            success = false;
            break;
        }
        if (!bib_write_field(output, document,
                             &entry->fields[item->index], diagnostic)) {
            success = false;
            break;
        }
        if (ARRAY_LEN(item->after) == 0) {
            str_append_byte(output, '\n');
        } else {
            BibSpan first_comment = item->after[0];
            int32 indent = 0;
            int32 line_start = output->len;
            int32 remaining;
            int32 line_width;
            char *line_text;

            while (first_comment.start - indent > 0
                    && document->source[first_comment.start - indent - 1]
                       == ' ') {
                indent += 1;
            }
            while (line_start > 0 && output->data[line_start - 1] != '\n') {
                line_start -= 1;
            }
            remaining = output->len - line_start;
            line_text = output->data + line_start;
            line_width = bib_comment_columns(line_text, remaining, 0);

            if (line_width + 2 > BIB_COMMENT_WIDTH || indent == 3) {
                STR_APPEND(output, "\n   ");
            } else {
                str_append_byte(output, ' ');
            }
            if (!bib_comment_write(output, document, first_comment,
                                   3, diagnostic)) {
                success = false;
                break;
            }
            str_append_byte(output, '\n');
            for (int32 j = 1; j < ARRAY_LEN(item->after); j += 1) {
                BibSpan comment = item->after[j];
                int32 original_indent = 0;
                int32 continuation_indent;

                while (comment.start - original_indent > 0
                        && document->source[comment.start - original_indent - 1]
                           == ' ') {
                    original_indent += 1;
                }
                continuation_indent = original_indent == 3 ? 3 : 2;
                if (continuation_indent == 3) {
                    STR_APPEND(output, "   ");
                } else {
                    STR_APPEND(output, "  ");
                }
                if (!bib_comment_write(output, document, comment,
                                       continuation_indent, diagnostic)) {
                    success = false;
                    break;
                }
                str_append_byte(output, '\n');
            }
        }
    }
    if (success) {
        success = bib_write_comments(output, document, sorted.tail, diagnostic);
        if (success) {
            str_append_byte(output, '}');
        }
    }
    bib_sorted_entry_free(&sorted);
    return success;
}

static bool
bib_write_special(String *output, BibDocument *document,
                  BibSection *section, BibEntry *entry,
                  BibFormatError *diagnostic) {
    BibSpan first;
    BibSpan last;

    if (section->kind == BIB_SECTION_STRING) {
        BibField *field = &entry->fields[0];

        first = (BibSpan){section->body.start, field->range.start};
        last = (BibSpan){field->range.end, section->body.end};
    } else {
        first = (BibSpan){section->body.start,
                          entry->special_value.range.start};
        last = (BibSpan){entry->special_value.range.end, section->body.end};
    }
    if (bib_gap_has_comment(document, first.start, first.end)
            || bib_gap_has_comment(document, last.start, last.end)) {
        bib_write_span(output, document, section->range);
        return true;
    }

    str_append_byte(output, '@');
    bib_write_lower_span(output, document, section->type);
    str_append_byte(output, '{');
    if (section->kind == BIB_SECTION_STRING) {
        str_append_byte(output, '\n');
        if (!bib_write_field(output, document, &entry->fields[0], diagnostic)) {
            return false;
        }
        str_append_byte(output, '\n');
    } else {
        if (!bib_wrap_value(output, document, &entry->special_value,
                            2 + section->type.end - section->type.start,
                            1, false, false, diagnostic)) {
            return false;
        }
    }
    str_append_byte(output, '}');
    return true;
}

static bool
bib_format_document_ordered(BibDocument *document, BibScan *scan, BibAst *ast,
                            BibFieldOrder *order, BibFieldOrder *entry_order,
                            String *output, BibFormatError *diagnostic) {
    int32 entry_index = 0;
    int32 *slots = NULL;
    bool success = true;

    if (document == NULL || scan == NULL || ast == NULL || output == NULL
            || order == NULL || entry_order == NULL) {
        return false;
    }

    if (diagnostic) {
        diagnostic->message = NULL;
        diagnostic->offset = -1;
    }
#if !OS_WINDOWS
    setlocale(LC_CTYPE, "");
    if (utf8_char_width(0x6C34) != 2) {
        setlocale(LC_CTYPE, "C.UTF-8");
    }
#endif
    str_clear(output);
    success = bib_entry_sort_slots(document, scan, ast, entry_order,
                                   &slots, diagnostic);
    if (!success) {
        str_clear(output);
        ARRAY_FREE(slots);
        return false;
    }

    for (int32 i = 0; i < ARRAY_LEN(scan->sections); i += 1) {
        BibSection *section = &scan->sections[i];
        BibEntry *entry;

        if (section->kind == BIB_SECTION_COMMENT) {
            if (!bib_comment_write(output, document, section->range,
                                   0, diagnostic)) {
                success = false;
                break;
            }
            continue;
        }
        if (section->kind != BIB_SECTION_ENTRY
                && section->kind != BIB_SECTION_STRING
                && section->kind != BIB_SECTION_PREAMBLE) {
            bib_write_span(output, document, section->range);
            continue;
        }
        if (entry_index >= ARRAY_LEN(ast->entries)) {
            success = false;
            break;
        }
        entry = &ast->entries[slots[i]];
        entry_index += 1;
        if (section->kind == BIB_SECTION_ENTRY) {
            if (!bib_write_regular(output, document,
                                   &scan->sections[entry->section_index], entry,
                                   order, diagnostic)) {
                success = false;
                break;
            }
        } else {
            if (!bib_write_special(output, document, section, entry,
                                   diagnostic)) {
                success = false;
                break;
            }
        }
    }
    ARRAY_FREE(slots);
    if (!success || entry_index != ARRAY_LEN(ast->entries)) {
        str_clear(output);
        return false;
    }

    {
        // Normalize whitespace after all sections have been written.
        int32 written = 0;
        int32 line_start = 0;
        int32 newlines = 0;

        for (int32 i = 0; i < output->len; i += 1) {
            char ch = output->data[i];
            bool crlf = ch == '\r' && i + 1 < output->len
                && output->data[i + 1] == '\n';

            if (ch == '\n' || crlf
                    || (ch == '\0' && i == output->len - 1)) {
                while (written > line_start
                        && (output->data[written - 1] == ' '
                            || output->data[written - 1] == '\t')) {
                    written -= 1;
                }
                if (written > line_start) {
                    newlines = 0;
                }
                if (ch == '\0' || newlines < 2) {
                    output->data[written] = ch;
                    written += 1;
                    if (crlf) {
                        output->data[written] = '\n';
                        written += 1;
                    }
                    newlines += 1;
                }
                if (crlf) {
                    i += 1;
                }
                line_start = written;
            } else {
                output->data[written] = ch;
                written += 1;
            }
        }
        while (written > line_start
                && (output->data[written - 1] == ' '
                    || output->data[written - 1] == '\t')) {
            written -= 1;
        }
        if (output->data) {
            str_set(output, output->data, written);
        }
    }

    // Restore the BOM only after wrapping and whitespace normalization.
    if (utf8_has_bom(document->source, document->source_len)) {
        str_append(output, document->source, BIB_UTF8_BOM_LEN);
        memmove64(output->data + BIB_UTF8_BOM_LEN, output->data,
                  output->len - BIB_UTF8_BOM_LEN);
        memcpy64(output->data, document->source, BIB_UTF8_BOM_LEN);
    }
    return true;
}

bool
bib_format_document(BibDocument *document, BibScan *scan, BibAst *ast,
                    String *output, BibFormatError *diagnostic) {
    BibFieldOrder order = {0};
    BibFieldOrder entry_order = {0};
    return bib_format_document_ordered(document, scan, ast, &order,
                                       &entry_order, output, diagnostic);
}

#if TESTING_bib_format
#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bib_tokenize.c"
#include "bib_parse.c"

int
main(void) {
    char input[] = "@ARTICLE{x, TITLE = \"Example\"}";
    char expected[] = "@article{x,\n  title = {Example},\n}";
    BibDocument document = {input, SIZEOF(input) - 1};
    BibScan scan = {0};
    BibAst ast = {0};
    String output = {0};
    BibFormatError diagnostic = {0};

    ASSERT(bib_scan_document(&document, &scan));
    ASSERT(bib_parse_document(&document, &scan, &ast));
    ASSERT(bib_format_document(&document, &scan, &ast, &output, &diagnostic));
    ASSERT_EQ(output.len, SIZEOF(expected) - 1);
    ASSERT_EQ(memcmp64(output.data, expected, output.len), 0);
    str_free(&output);
    bib_ast_free(&ast);
    bib_scan_free(&scan);
    return 0;
}
#endif /* TESTING_bib_format */

#endif /* BIB_FORMAT_C */
