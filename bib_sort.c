#if !defined(BIB_SORT_C)
#define BIB_SORT_C

#if !defined(TESTING_bib_sort)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_sort 1
  #else
  #define TESTING_bib_sort 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"

typedef struct BibFieldPriority {
    char *name;
    int32 length;
} BibFieldPriority;

typedef struct BibFieldOrder {
    BibFieldPriority *priorities;
} BibFieldOrder;

typedef struct BibSortedField {
    BibSpan *before;
    BibSpan *after;
    int32 index;
    int32 priority;
} BibSortedField;

typedef struct BibSortedEntry {
    BibSortedField *fields;
    BibSpan *tail;
} BibSortedEntry;

static char bib_default_field_order[] =
    "author,year,title,doi,editor,journal,booktitle,volume,number,pages,"
    "publisher,address,month,url,annotation,abstract,note";

static char
bib_sort_lower(char ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return ch + 'a' - 'A';
    }
    return ch;
}

static bool
bib_sort_name_equal(char *left, int32 left_len, char *right, int32 right_len) {
    if (left_len != right_len) {
        return false;
    }
    for (int32 i = 0; i < left_len; i += 1) {
        if (bib_sort_lower(left[i]) != bib_sort_lower(right[i])) {
            return false;
        }
    }
    return true;
}

static bool
bib_sort_is_space(char ch) {
    return ch == ' ' || ch == '\t';
}

static bool
bib_field_order_init(BibFieldOrder *order, char *spec) {
    int32 pos = 0;
    int32 len;

    if (spec == NULL) {
        spec = bib_default_field_order;
    }
    if (strequal(spec, "none")) {
        return true;
    }
    len = strlen32(spec);
    if (len == 0) {
        return false;
    }
    while (pos < len) {
        BibFieldPriority item = {0};

        while (pos < len && bib_sort_is_space(spec[pos])) {
            pos += 1;
        }
        item.name = spec + pos;
        while (pos < len) {
            char ch = spec[pos];

            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
                  || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'
                  || ch == ':' || ch == '.' || ch == '+')) {
                break;
            }
            pos += 1;
        }
        item.length = (int32)(spec + pos - item.name);
        if (item.length == 0) {
            return false;
        }
        while (pos < len && bib_sort_is_space(spec[pos])) {
            pos += 1;
        }
        if (pos < len && spec[pos] != ',') {
            return false;
        }
        for (int32 i = 0; i < ARRAY_LEN(order->priorities); i += 1) {
            BibFieldPriority *other = &order->priorities[i];

            if (bib_sort_name_equal(item.name, item.length,
                                    other->name, other->length)) {
                return false;
            }
        }
        ARRAY_PUSH(order->priorities, item);
        if (pos < len) {
            pos += 1;
            if (pos == len) {
                return false;
            }
        }
    }
    return true;
}

static void
bib_field_order_free(BibFieldOrder *order) {
    ARRAY_FREE(order->priorities);
    return;
}

static void
bib_collect_gap_comments(BibDocument *document, int32 start, int32 end,
                         BibSortedField *previous, BibSortedField *next,
                         BibSpan **tail) {
    char *source = document->source;
    bool same_line = true;
    int32 newlines = 0;
    int32 pos = start;

    while (pos < end) {
        BibSpan comment = {pos, pos};
        int32 indent_start;
        bool marked_continuation;

        if (source[pos] == '\n') {
            same_line = false;
            newlines += 1;
        } else if (source[pos] == '\r') {
            same_line = false;
        }
        if (source[pos] != '%') {
            pos += 1;
            continue;
        }
        comment.start = pos;
        indent_start = pos;
        while (indent_start > start && source[indent_start - 1] == ' ') {
            indent_start -= 1;
        }
        marked_continuation = pos - indent_start == 3
            && indent_start > start && source[indent_start - 1] == '\n';
        while (pos < end && source[pos] != '\n' && source[pos] != '\r') {
            pos += 1;
        }
        comment.end = pos;
        if (previous && (same_line || (newlines == 1
                                        && marked_continuation))) {
            ARRAY_PUSH(previous->after, comment);
        } else if (next) {
            ARRAY_PUSH(next->before, comment);
        } else if (tail) {
            ARRAY_PUSH(*tail, comment);
        }
        same_line = false;
        newlines = 0;
    }
    return;
}

static void
bib_sorted_entry_init(BibDocument *document, BibSection *section,
                      BibEntry *entry, BibFieldOrder *order,
                      BibSortedEntry *sorted) {
    int32 prev_end = entry->key.end;

    for (int32 i = 0; i < ARRAY_LEN(entry->fields); i += 1) {
        BibSortedField item = {0};

        BibField *field = &entry->fields[i];
        char *name = document->source + field->name.start;
        int32 length = field->name.end - field->name.start;

        item.index = i;
        item.priority = ARRAY_LEN(order->priorities);
        for (int32 j = 0; j < ARRAY_LEN(order->priorities); j += 1) {
            BibFieldPriority *priority = &order->priorities[j];

            if (bib_sort_name_equal(name, length,
                                    priority->name, priority->length)) {
                item.priority = j;
                break;
            }
        }
        ARRAY_PUSH(sorted->fields, item);
    }
    for (int32 i = 0; i < ARRAY_LEN(sorted->fields); i += 1) {
        BibSortedField *previous = NULL;
        BibSortedField *next = &sorted->fields[i];

        if (i > 0) {
            previous = &sorted->fields[i - 1];
        }
        bib_collect_gap_comments(document, prev_end,
                                 entry->fields[i].range.start,
                                 previous, next, NULL);
        prev_end = entry->fields[i].range.end;
    }
    if (ARRAY_LEN(sorted->fields) > 0) {
        BibSortedField *last = &sorted->fields[ARRAY_LEN(sorted->fields) - 1];

        bib_collect_gap_comments(document, prev_end, section->body.end,
                                 last, NULL, &sorted->tail);
    }
    for (int32 i = 1; i < ARRAY_LEN(sorted->fields); i += 1) {
        BibSortedField item = sorted->fields[i];
        int32 pos = i;

        while (pos > 0 && sorted->fields[pos - 1].priority > item.priority) {
            sorted->fields[pos] = sorted->fields[pos - 1];
            pos -= 1;
        }
        sorted->fields[pos] = item;
    }
    return;
}

static void
bib_sorted_entry_free(BibSortedEntry *sorted) {
    for (int32 i = 0; i < ARRAY_LEN(sorted->fields); i += 1) {
        ARRAY_FREE(sorted->fields[i].before);
        ARRAY_FREE(sorted->fields[i].after);
    }
    ARRAY_FREE(sorted->fields);
    ARRAY_FREE(sorted->tail);
    return;
}

typedef struct BibEntrySortSlot {
    int32 section_index;
    int32 entry_index;
    int32 blockers;
    bool placed;
} BibEntrySortSlot;

static bool
bib_sort_is_whitespace(BibDocument *document, BibSpan range) {
    for (int32 i = range.start; i < range.end; i += 1) {
        char ch = document->source[i];

        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
            return false;
        }
    }
    return true;
}

static BibSpan
bib_entry_sort_value(BibDocument *document, BibEntry *entry,
                     BibFieldPriority *priority) {
    BibSpan range = {-1, -1};

    if (bib_sort_name_equal(priority->name, priority->length, "key", 3)) {
        return entry->key;
    }
    for (int32 i = 0; i < ARRAY_LEN(entry->fields); i += 1) {
        BibField *field = &entry->fields[i];
        int32 length = field->name.end - field->name.start;

        if (!bib_sort_name_equal(document->source + field->name.start,
                                 length, priority->name, priority->length)) {
            continue;
        }
        range = field->value.range;
        if (ARRAY_LEN(field->value.parts) == 1) {
            BibValuePart *part = &field->value.parts[0];

            range = part->range;
            if (part->kind != BIB_VALUE_BARE) {
                range.start += 1;
                range.end -= 1;
            }
        }
        while (range.start < range.end
                && bib_sort_is_space(document->source[range.start])) {
            range.start += 1;
        }
        while (range.end > range.start
                && bib_sort_is_space(document->source[range.end - 1])) {
            range.end -= 1;
        }
        return range;
    }
    return range;
}

static bool
bib_sort_value_space(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static int32
bib_sort_next_character(BibDocument *document, BibSpan span, int32 *pos) {
    char *source = document->source;

    if (*pos == span.start) {
        while (*pos < span.end && bib_sort_value_space(source[*pos])) {
            *pos += 1;
        }
    }
    if (*pos >= span.end) {
        return -1;
    }
    if (bib_sort_value_space(source[*pos])) {
        while (*pos < span.end && bib_sort_value_space(source[*pos])) {
            *pos += 1;
        }
        return *pos >= span.end ? -1 : ' ';
    }
    return (uint8)bib_sort_lower(source[(*pos)++]);
}

static int32
bib_sort_compare_spans(BibDocument *document, BibSpan left, BibSpan right) {
    int32 l_pos = left.start;
    int32 r_pos = right.start;

    if (left.start < 0 || right.start < 0) {
        return left.start < 0 ? (right.start < 0 ? 0 : 1) : -1;
    }
    while (true) {
        int32 l = bib_sort_next_character(document, left, &l_pos);
        int32 r = bib_sort_next_character(document, right, &r_pos);

        if (l != r) {
            return l < r ? -1 : 1;
        }
        if (l < 0) {
            return 0;
        }
    }
}

static int32
bib_entry_sort_compare(BibDocument *document, BibEntry *left,
                       BibEntry *right, BibFieldOrder *order) {
    for (int32 i = 0; i < ARRAY_LEN(order->priorities); i += 1) {
        BibFieldPriority *priority = &order->priorities[i];
        BibSpan l = bib_entry_sort_value(document, left, priority);
        BibSpan r = bib_entry_sort_value(document, right, priority);
        int32 comparison = bib_sort_compare_spans(document, l, r);

        if (comparison != 0) {
            return comparison;
        }
    }
    return bib_sort_compare_spans(document, left->key, right->key);
}

static bool
bib_entry_crossref_is(BibDocument *document, BibEntry *child,
                      BibEntry *parent) {
    for (int32 i = 0; i < ARRAY_LEN(child->fields); i += 1) {
        BibField *field = &child->fields[i];
        BibSpan value;
        BibValuePart *part;
        int32 len = field->name.end - field->name.start;

        if (!bib_sort_name_equal(document->source + field->name.start,
                                 len, "crossref", 8)
                || ARRAY_LEN(field->value.parts) != 1) {
            continue;
        }
        part = &field->value.parts[0];
        value = part->range;
        if (part->kind != BIB_VALUE_BARE) {
            value.start += 1;
            value.end -= 1;
        }
        while (value.start < value.end
                && bib_sort_value_space(document->source[value.start])) {
            value.start += 1;
        }
        while (value.end > value.start
                && bib_sort_value_space(document->source[value.end - 1])) {
            value.end -= 1;
        }
        if (value.end - value.start != parent->key.end - parent->key.start) {
            continue;
        }
        if (memcmp64(document->source + value.start,
                     document->source + parent->key.start,
                     value.end - value.start) == 0) {
            return true;
        }
    }
    return false;
}

static bool
bib_sort_entry_run(BibDocument *document, BibAst *ast,
                   BibFieldOrder *order, BibEntrySortSlot *items,
                   int32 *slots, BibFormatError *diagnostic) {
    int32 count = ARRAY_LEN(items);

    if (count < 2 || ARRAY_LEN(order->priorities) == 0) {
        return true;
    }
    for (int32 i = 0; i < count; i += 1) {
        for (int32 j = 0; j < count; j += 1) {
            BibEntry *child = &ast->entries[items[j].entry_index];
            BibEntry *parent = &ast->entries[items[i].entry_index];

            if (i != j && bib_entry_crossref_is(document, child, parent)) {
                items[i].blockers += 1;
            }
        }
    }
    for (int32 pos = 0; pos < count; pos += 1) {
        int32 best = -1;

        for (int32 i = 0; i < count; i += 1) {
            BibEntry *candidate;
            BibEntry *current;

            if (items[i].placed || items[i].blockers > 0) {
                continue;
            }
            if (best < 0) {
                best = i;
                continue;
            }
            candidate = &ast->entries[items[i].entry_index];
            current = &ast->entries[items[best].entry_index];
            if (bib_entry_sort_compare(document, candidate, current,
                                       order) < 0) {
                best = i;
            }
        }
        if (best < 0) {
            if (diagnostic) {
                diagnostic->message = "Cyclic crossref dependencies";
                diagnostic->offset =
                    ast->entries[items[0].entry_index].key.start;
            }
            return false;
        }
        items[best].placed = true;
        slots[items[pos].section_index] = items[best].entry_index;
        for (int32 i = 0; i < count; i += 1) {
            BibEntry *child = &ast->entries[items[best].entry_index];
            BibEntry *parent = &ast->entries[items[i].entry_index];

            if (!items[i].placed
                    && bib_entry_crossref_is(document, child, parent)) {
                items[i].blockers -= 1;
            }
        }
    }
    return true;
}

static bool
bib_entry_sort_slots(BibDocument *document, BibScan *scan, BibAst *ast,
                     BibFieldOrder *order, int32 **slots,
                     BibFormatError *diagnostic) {
    for (int32 i = 0; i < ARRAY_LEN(scan->sections); i += 1) {
        int32 empty = -1;

        ARRAY_PUSH(*slots, empty);
    }
    for (int32 i = 0; i < ARRAY_LEN(ast->entries); i += 1) {
        int32 section = ast->entries[i].section_index;

        if (section < 0 || section >= ARRAY_LEN(*slots)
                || (*slots)[section] >= 0) {
            return false;
        }
        (*slots)[section] = i;
    }
    for (int32 start = 0; start < ARRAY_LEN(scan->sections); start += 1) {
        BibEntrySortSlot *items = NULL;
        bool success;
        int32 end;

        if (scan->sections[start].kind != BIB_SECTION_ENTRY) {
            continue;
        }
        end = start;
        while (end < ARRAY_LEN(scan->sections)) {
            BibSection *section = &scan->sections[end];

            if (section->kind == BIB_SECTION_ENTRY) {
                BibEntrySortSlot item = {0};

                item.section_index = end;
                item.entry_index = (*slots)[end];
                ARRAY_PUSH(items, item);
            } else if (section->kind != BIB_SECTION_TEXT
                    || !bib_sort_is_whitespace(document, section->range)) {
                break;
            }
            end += 1;
        }
        success = true;
        if (ARRAY_LEN(items) > 1 && ARRAY_LEN(order->priorities) > 0) {
            success = bib_sort_entry_run(document, ast, order, items,
                                         *slots, diagnostic);
        }
        ARRAY_FREE(items);
        if (!success) {
            return false;
        }
        start = end - 1;
    }
    return true;
}

#if TESTING_bib_sort
#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bib_tokenize.c"
#include "bib_parse.c"

int
main(void) {
    char input[] = "@article{x, title={T}, author={A}}";
    BibDocument document = {input, SIZEOF(input) - 1};
    BibScan scan = {0};
    BibAst ast = {0};
    BibSortedEntry sorted = {0};
    BibFieldOrder order = {0};

    ASSERT(bib_field_order_init(&order, "year, Author, title"));
    ASSERT_EQ(ARRAY_LEN(order.priorities), 3);
    bib_field_order_free(&order);

    ASSERT(!bib_field_order_init(&order, "author,AUTHOR"));
    bib_field_order_free(&order);
    ASSERT(!bib_field_order_init(&order, "title,"));
    bib_field_order_free(&order);
    ASSERT(!bib_field_order_init(&order, "year,,title"));
    bib_field_order_free(&order);
    ASSERT(!bib_field_order_init(&order, "title,!illegal"));
    bib_field_order_free(&order);
    ASSERT(bib_field_order_init(&order, "none"));
    ASSERT_EQ(ARRAY_LEN(order.priorities), 0);
    bib_field_order_free(&order);

    ASSERT(bib_scan_document(&document, &scan));
    ASSERT(bib_parse_document(&document, &scan, &ast));
    ASSERT(bib_field_order_init(&order, NULL));
    bib_sorted_entry_init(&document, &scan.sections[0], &ast.entries[0],
                          &order, &sorted);
    ASSERT_EQ(ARRAY_LEN(sorted.fields), 2);
    ASSERT_EQ(sorted.fields[0].index, 1);
    ASSERT_EQ(sorted.fields[1].index, 0);
    bib_sorted_entry_free(&sorted);
    bib_field_order_free(&order);
    bib_ast_free(&ast);
    bib_scan_free(&scan);
    return 0;
}
#endif /* TESTING_bib_sort */

#endif /* BIB_SORT_C */
