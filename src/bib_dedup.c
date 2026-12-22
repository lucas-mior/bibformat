#if !defined(BIB_DEDUP_C)
#define BIB_DEDUP_C

#if !defined(TESTING_bib_dedup)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_dedup 1
  #else
  #define TESTING_bib_dedup 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"
#include "bib_parse.c"
#include "bib_format.c"

typedef struct BibDedupDiagnostic {
    char *message;
    int32 offset;
    BibSpan key;
    BibSpan field;
} BibDedupDiagnostic;

static bool
bib_dedup_field_name_equal(BibDocument *document, BibField *left,
                           BibField *right) {
    return striqual2(document->source + left->name.start,
                     left->name.end - left->name.start,
                     document->source + right->name.start,
                     right->name.end - right->name.start);
}

static bool
bib_dedup_values_equal(BibDocument *document, BibValue *left, BibValue *right) {
    if (ARRAY_LEN(left->parts) != ARRAY_LEN(right->parts)) {
        return false;
    }

    for (int32 i = 0; i < ARRAY_LEN(left->parts); i += 1) {
        BibValuePart *a = &left->parts[i];
        BibValuePart *b = &right->parts[i];
        BibSpan a_span = a->range;
        BibSpan b_span = b->range;

        if (a->kind != BIB_VALUE_BARE) {
            a_span.start += 1;
            a_span.end -= 1;
        }
        if (b->kind != BIB_VALUE_BARE) {
            b_span.start += 1;
            b_span.end -= 1;
        }
        if (bib_sort_compare_spans(document, a_span, b_span) != 0) {
            return false;
        }
    }
    return true;
}

static bool
bib_dedup_find_entries(BibDocument *document, BibScan *scan, BibAst *ast,
                       int32 *representatives, BibDedupDiagnostic *diagnostic,
                       bool *has_duplicates) {
    for (int32 i = 0; i < ARRAY_LEN(ast->entries); i += 1) {
        BibEntry *entry = &ast->entries[i];
        BibSection *section = &scan->sections[entry->section_index];

        representatives[i] = i;
        if (section->kind != BIB_SECTION_ENTRY) {
            continue;
        }
        for (int32 j = 0; j < i; j += 1) {
            BibEntry *previous = &ast->entries[j];
            BibSection *previous_section =
                &scan->sections[previous->section_index];

            if (previous_section->kind != BIB_SECTION_ENTRY
                    || bib_sort_compare_spans(document, entry->key,
                                              previous->key) != 0) {
                continue;
            }
            representatives[i] = representatives[j];
            *has_duplicates = true;
            if (bib_sort_compare_spans(document, section->type,
                                       previous_section->type) != 0) {
                diagnostic->message = "Conflicting entry types";
                diagnostic->offset = section->type.start;
                diagnostic->key = entry->key;
                return false;
            }
            break;
        }
        if (representatives[i] == i) {
            continue;
        }
        for (int32 k = 0; k < ARRAY_LEN(entry->fields); k += 1) {
            BibField *field = &entry->fields[k];

            for (int32 j = 0; j < i; j += 1) {
                BibEntry *previous = &ast->entries[j];

                if (representatives[j] != representatives[i]) {
                    continue;
                }
                for (int32 n = 0; n < ARRAY_LEN(previous->fields); n += 1) {
                    BibField *other = &previous->fields[n];

                    if (!bib_dedup_field_name_equal(document, field, other)) {
                        continue;
                    }
                    if (!bib_dedup_values_equal(document, &field->value,
                                                &other->value)) {
                        diagnostic->message = "Conflicting duplicate field";
                        diagnostic->offset = field->value.range.start;
                        diagnostic->key = entry->key;
                        diagnostic->field = field->name;
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

static bool
bib_dedup_field_is_old(BibDocument *document, BibAst *ast,
                       int32 *representatives, int32 entry_index,
                       int32 field_index) {
    BibField *field = &ast->entries[entry_index].fields[field_index];

    for (int32 i = 0; i <= entry_index; i += 1) {
        BibEntry *entry = &ast->entries[i];
        int32 limit = ARRAY_LEN(entry->fields);

        if (representatives[i] != representatives[entry_index]) {
            continue;
        }
        if (i == entry_index) {
            limit = field_index;
        }
        for (int32 j = 0; j < limit; j += 1) {
            if (bib_dedup_field_name_equal(document, field,
                                           &entry->fields[j])) {
                return true;
            }
        }
    }
    return false;
}

static void
bib_dedup_write_comments(String *output, BibDocument *document,
                         BibSpan *comments) {
    for (int32 i = 0; i < ARRAY_LEN(comments); i += 1) {
        BibSpan comment = comments[i];

        STR_APPEND(output, "  ");
        str_append(output, document->source + comment.start,
                   comment.end - comment.start);
        str_append_byte(output, '\n');
    }
    return;
}

static void
bib_dedup_write_additions(String *output, BibDocument *document,
                          BibScan *scan, BibAst *ast, int32 *representatives,
                          int32 representative) {
    BibFieldOrder order = {0};

    for (int32 i = representative + 1; i < ARRAY_LEN(ast->entries); i += 1) {
        BibEntry *entry = &ast->entries[i];
        BibSection *section = &scan->sections[entry->section_index];
        BibSortedEntry sorted = {0};

        if (representatives[i] != representative) {
            continue;
        }
        if (ARRAY_LEN(entry->fields) == 0) {
            BibSpan *comments = NULL;

            bib_collect_gap_comments(document, entry->key.end,
                                     section->body.end, NULL, NULL,
                                     &comments);
            bib_dedup_write_comments(output, document, comments);
            ARRAY_FREE(comments);
            continue;
        }
        bib_sorted_entry_init(document, section, entry, &order, &sorted);
        for (int32 j = 0; j < ARRAY_LEN(sorted.fields); j += 1) {
            BibSortedField *item = &sorted.fields[j];
            BibField *field = &entry->fields[item->index];

            bib_dedup_write_comments(output, document, item->before);
            if (!bib_dedup_field_is_old(document, ast, representatives, i,
                                        item->index)) {
                STR_APPEND(output, "  ");
                str_append(output, document->source + field->range.start,
                           field->range.end - field->range.start);
                STR_APPEND(output, ",\n");
            }
            bib_dedup_write_comments(output, document, item->after);
        }
        bib_dedup_write_comments(output, document, sorted.tail);
        bib_sorted_entry_free(&sorted);
    }
    return;
}

static int32
bib_dedup_key_separator(BibDocument *document, BibSection *section,
                        BibEntry *entry) {
    char *source = document->source;
    int32 pos = entry->key.end;

    while (pos < section->body.end) {
        if (bib_is_space(source[pos])) {
            pos += 1;
        } else if (source[pos] == '%') {
            while (pos < section->body.end && source[pos] != '\n') {
                pos += 1;
            }
        } else {
            return source[pos] == ',' ? pos : -1;
        }
    }
    return -1;
}

static void
bib_dedup_write_entry(String *output, BibDocument *document,
                      BibScan *scan, BibAst *ast, int32 *representatives,
                      int32 entry_index) {
    BibEntry *entry = &ast->entries[entry_index];
    BibSection *section = &scan->sections[entry->section_index];
    String additions = {0};
    int32 comma;

    bib_dedup_write_additions(&additions, document, scan, ast,
                              representatives, entry_index);
    if (additions.len == 0) {
        str_append(output, document->source + section->range.start,
                   section->range.end - section->range.start);
        str_free(&additions);
        return;
    }

    str_append(output, document->source + section->range.start,
               entry->key.end - section->range.start);
    STR_APPEND(output, ",\n");
    str_append(output, additions.data, additions.len);
    comma = bib_dedup_key_separator(document, section, entry);
    if (comma >= 0) {
        str_append(output, document->source + entry->key.end,
                   comma - entry->key.end);
        str_append(output, document->source + comma + 1,
                   section->range.end - comma - 1);
    } else {
        str_append(output, document->source + entry->key.end,
                   section->range.end - entry->key.end);
    }
    str_free(&additions);
    return;
}

static bool
bib_dedup_document(BibDocument *document, BibScan *scan, BibAst *ast,
                   String *merged, BibDedupDiagnostic *diagnostic,
                   bool *changed) {
    int32 *representatives;
    bool success;

    *changed = false;
    diagnostic->message = NULL;
    diagnostic->field = (BibSpan){0};
    if (ARRAY_LEN(ast->entries) == 0) {
        return true;
    }

    ARRAY_INIT_COUNT(representatives, ARRAY_LEN(ast->entries));
    success = bib_dedup_find_entries(document, scan, ast, representatives,
                                     diagnostic, changed);
    if (!success || !*changed) {
        ARRAY_FREE(representatives);
        return success;
    }

    if (utf8_has_bom(document->source, document->source_len)) {
        str_append(merged, document->source, BIB_UTF8_BOM_LEN);
    }
    for (int32 i = 0; i < ARRAY_LEN(scan->sections); i += 1) {
        BibSection *section = &scan->sections[i];
        int32 entry_index = -1;

        if (section->kind == BIB_SECTION_ENTRY) {
            for (int32 j = 0; j < ARRAY_LEN(ast->entries); j += 1) {
                if (ast->entries[j].section_index == i) {
                    entry_index = j;
                    break;
                }
            }
        }
        if (entry_index >= 0) {
            if (representatives[entry_index] == entry_index) {
                bib_dedup_write_entry(merged, document, scan, ast,
                                      representatives, entry_index);
            }
        } else {
            str_append(merged, document->source + section->range.start,
                       section->range.end - section->range.start);
        }
    }
    ARRAY_FREE(representatives);
    return true;
}

static bool
bib_format_document_dedup(BibDocument *document, BibScan *scan,
                          BibAst *ast, BibFieldOrder *order,
                          BibFieldOrder *entry_order, String *output,
                          BibFormatError *diagnostic,
                          BibDedupDiagnostic *dedup_diagnostic) {
    BibDocument merged_document = {0};
    BibScan merged_scan = {0};
    BibAst merged_ast = {0};
    String merged = {0};
    bool changed;
    bool success;

    if (!bib_dedup_document(document, scan, ast, &merged, dedup_diagnostic,
                            &changed)) {
        str_free(&merged);
        return false;
    }
    if (!changed) {
        str_free(&merged);
        return bib_format_document_ordered(document, scan, ast, order,
                                           entry_order, output, diagnostic);
    }
    if (merged.len >= INT32_MAX) {
        diagnostic->message = "Merged bibliography exceeds the size limit";
        diagnostic->offset = 0;
        str_free(&merged);
        return false;
    }

    merged_document.source = merged.data;
    merged_document.source_len = (int32)merged.len;
    success = bib_scan_document(&merged_document, &merged_scan)
              && bib_parse_document(&merged_document, &merged_scan,
                                    &merged_ast);
    if (success) {
        success = bib_format_document_ordered(&merged_document,
                                              &merged_scan, &merged_ast, order,
                                              entry_order, output, diagnostic);
    } else {
        diagnostic->message = "Internal merged bibliography parse failure";
        diagnostic->offset = 0;
    }
    bib_ast_free(&merged_ast);
    bib_scan_free(&merged_scan);
    str_free(&merged);
    return success;
}

#if TESTING_bib_dedup
#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bib_tokenize.c"
#include "bib_parse.c"
#include "bib_format.c"

int
main(void) {
    char input[] =
        "@article{Key, title={A}}\n"
        "@article{key, TITLE=\"a\", year={2024}}\n";
    BibDocument document = {input, SIZEOF(input) - 1};
    BibScan scan = {0};
    BibAst ast = {0};
    BibScan merged_scan = {0};
    BibAst merged_ast = {0};
    BibDocument merged_document = {0};
    BibFieldOrder order = {0};
    BibFieldOrder entry_order = {0};
    BibDedupDiagnostic dedup_diagnostic = {0};
    BibFormatError diagnostic = {0};
    String additions = {0};
    String merged = {0};
    String output = {0};
    int32 *representatives = NULL;
    bool changed = false;

    ASSERT(bib_scan_document(&document, &scan));
    ASSERT(bib_parse_document(&document, &scan, &ast));
    for (int32 i = 0; i < ARRAY_LEN(ast.entries); i += 1) {
        ARRAY_PUSH(representatives, i);
    }
    ASSERT(bib_dedup_find_entries(&document, &scan, &ast, representatives,
                                  &dedup_diagnostic, &changed));
    ASSERT(changed);
    ASSERT_EQ(representatives[1], 0);
    ASSERT_GE(bib_dedup_key_separator(&document, &scan.sections[0],
                                      &ast.entries[0]), 0);
    bib_dedup_write_additions(&additions, &document, &scan, &ast,
                              representatives, 0);
    ASSERT_EQ(additions.data, additions.len, "  year={2024},\n");
    ASSERT(bib_dedup_document(&document, &scan, &ast, &merged,
                              &dedup_diagnostic, &changed));
    ASSERT(changed);
    merged_document.source = merged.data;
    merged_document.source_len = (int32)merged.len;
    ASSERT(bib_scan_document(&merged_document, &merged_scan));
    ASSERT(bib_parse_document(&merged_document, &merged_scan, &merged_ast));
    ASSERT_EQ(ARRAY_LEN(merged_ast.entries), 1);
    ASSERT_EQ(ARRAY_LEN(merged_ast.entries[0].fields), 2);
    ASSERT(bib_field_order_init(&order, NULL, 0));
    ASSERT(bib_field_order_init(&entry_order, SL("key")));
    ASSERT(bib_format_document_dedup(&document, &scan, &ast, &order,
                                     &entry_order, &output, &diagnostic,
                                     &dedup_diagnostic));
    str_clear(&output);
    ASSERT(bib_format_document_dedup(&document, &scan, &ast, &order,
                                     &entry_order, &output, &diagnostic,
                                     &dedup_diagnostic));
    bib_field_order_free(&entry_order);
    bib_field_order_free(&order);
    ARRAY_FREE(representatives);
    str_free(&output);
    str_free(&merged);
    str_free(&additions);
    bib_ast_free(&merged_ast);
    bib_scan_free(&merged_scan);
    bib_ast_free(&ast);
    bib_scan_free(&scan);
    return 0;
}
#endif /* TESTING_bib_dedup */

#endif /* BIB_DEDUP_C */
