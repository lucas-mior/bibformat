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
    "author,editor,title,journal,booktitle,year,volume,number,pages,"
    "publisher,address,month,doi,url,annotation,abstract,note";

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
    int32 pos = start;

    while (pos < end) {
        BibSpan comment = {pos, pos};

        if (source[pos] == '\n' || source[pos] == '\r') {
            same_line = false;
        }
        if (source[pos] != '%') {
            pos += 1;
            continue;
        }
        comment.start = pos;
        while (pos < end && source[pos] != '\n' && source[pos] != '\r') {
            pos += 1;
        }
        comment.end = pos;
        if (previous && same_line) {
            ARRAY_PUSH(previous->after, comment);
        } else if (next) {
            ARRAY_PUSH(next->before, comment);
        } else if (tail) {
            ARRAY_PUSH(*tail, comment);
        }
        same_line = false;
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
