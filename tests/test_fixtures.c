#if !defined(TEST_FIXTURES_C)
#define TEST_FIXTURES_C

#define CBASE_IMPLEMENT 1
#include "cbase.h"
#include "bibformat.h"
#include "bib_tokenize.c"
#include "bib_parse.c"
#include "bib_format.c"

#define BIB_TEST_PATH_LIMIT 4096

static bool
bib_check_scanned_bytes(BibDocument *document, BibScan *scan,
                        char *expected, int32 expected_len) {
    char *actual = malloc2(document->source_len + 1);
    int32 offset = 0;
    bool matches;

    for (int32 i = 0; i < ARRAY_LEN(scan->sections); i += 1) {
        BibSection *section = &scan->sections[i];
        int32 start = section->range.start;
        int32 end = section->range.end;
        int32 length = end - start;

        if (start != offset || end > document->source_len || end <= start) {
            free2(actual, document->source_len + 1);
            return false;
        }

        if (section->kind >= BIB_SECTION_ENTRY) {
            if (document->source[start] != '@'
                    || section->type.start <= start
                    || section->type.end > section->body.start
                    || section->body.end >= end) {
                free2(actual, document->source_len + 1);
                return false;
            }
        }

        memcpy64(actual + offset, document->source + start, length);
        offset = end;
    }
    matches = offset == document->source_len && offset == expected_len;
    if (matches && offset > 0) {
        matches = memcmp64(actual, expected, offset) == 0;
    }
    if (!matches) {
        int32 first = 0;
        int32 limit = offset < expected_len ? offset : expected_len;
        while (first < limit && actual[first] == expected[first]) {
            first += 1;
        }
        error2("First differing byte: %d (actual length %d, expected %d)\n",
               first, offset, expected_len);
    }
    free2(actual, document->source_len + 1);
    return matches;
}

static bool
bib_check_ast(BibDocument *document, BibScan *scan, BibAst *ast) {
    int32 expected_entries = 0;

    for (int32 i = 0; i < ARRAY_LEN(scan->sections); i += 1) {
        enum BibSectionKind kind = scan->sections[i].kind;

        if (kind == BIB_SECTION_ENTRY || kind == BIB_SECTION_STRING
                || kind == BIB_SECTION_PREAMBLE) {
            expected_entries += 1;
        }
    }
    if (ARRAY_LEN(ast->entries) != expected_entries) {
        return false;
    }

    for (int32 i = 0; i < ARRAY_LEN(ast->entries); i += 1) {
        BibEntry *entry = &ast->entries[i];
        BibSection *section;

        if (entry->section_index < 0
                || entry->section_index >= ARRAY_LEN(scan->sections)) {
            return false;
        }

        section = &scan->sections[entry->section_index];
        if (section->body.start > section->body.end) {
            return false;
        }

        if (section->kind == BIB_SECTION_ENTRY
                && (entry->key.start < section->body.start
                    || entry->key.end <= entry->key.start
                    || entry->key.end > section->body.end)) {
            return false;
        }
        if (section->kind == BIB_SECTION_STRING
                && ARRAY_LEN(entry->fields) != 1) {
            return false;
        }
        if (section->kind == BIB_SECTION_PREAMBLE
                && ARRAY_LEN(entry->special_value.parts) == 0) {
            return false;
        }
        for (int32 j = 0; j < ARRAY_LEN(entry->fields); j += 1) {
            BibField *field = &entry->fields[j];

            if (field->name.start < section->body.start
                    || field->name.end <= field->name.start
                    || field->name.end > section->body.end
                    || ARRAY_LEN(field->value.parts) == 0) {
                return false;
            }
            for (int32 k = 0; k < ARRAY_LEN(field->value.parts); k += 1) {
                BibValuePart *part = &field->value.parts[k];

                if (part->range.start < field->value.range.start
                        || part->range.end > field->value.range.end
                        || part->range.end <= part->range.start
                        || part->range.end > document->source_len) {
                    return false;
                }
            }
        }
    }

    return true;
}

static bool
bib_check_formatted_bytes(BibDocument *document, BibScan *scan,
                          BibAst *ast, char *expected, int32 expected_len,
                          char *order_spec, int32 order_spec_len,
                          char *sort_spec, int32 sort_spec_len,
                          bool allow_overwidth) {
    String actual = {0};
    String repeated = {0};
    BibFormatError diagnostic = {0};
    BibFieldOrder order = {0};
    BibFieldOrder entry_order = {0};
    BibDocument second_document = {0};
    BibScan second_scan = {0};
    BibAst second_ast = {0};
    bool matches;

    matches = !order_spec
        || bib_field_order_init(&order, order_spec, order_spec_len);
    if (matches && sort_spec) {
        matches = bib_field_order_init(&entry_order, sort_spec, sort_spec_len);
    }
    if (matches) {
        matches = bib_format_document_ordered(document, scan, ast, &order,
                                              &entry_order, &actual,
                                              &diagnostic);
    }
    if (matches) {
        matches = actual.len == expected_len;
    }
    if (matches && expected_len > 0) {
        matches = memcmp64(actual.data, expected, expected_len) == 0;
    }
    if (!matches) {
        int32 first = 0;
        int32 limit = actual.len < expected_len ? actual.len : expected_len;

        while (first < limit && actual.data[first] == expected[first]) {
            first += 1;
        }
        error2("Formatted fixture mismatch at byte %d (%d vs %d bytes)\n",
               first, actual.len, expected_len);
    } else {
        int32 line_start = 0;
        int32 line_number = 1;

        for (int32 i = 0; i <= actual.len; i += 1) {
            int32 line_end = i;

            if (i < actual.len && actual.data[i] != '\n') {
                continue;
            }

            if (line_end > line_start && actual.data[line_end - 1] == '\r') {
                line_end -= 1;
            }
            if (line_end > line_start
                    && bib_comment_columns(actual.data + line_start,
                                           line_end - line_start, 0) > 80
                    && !allow_overwidth) {
                error2("Formatted output exceeds 80 columns on line %d\n",
                       line_number);
                matches = false;
                break;
            }
            line_start = i + 1;
            line_number += 1;
        }
        if (!matches) {
            goto done_format;
        }
        second_document.source = actual.data;
        second_document.source_len = actual.len;
        matches = bib_scan_document(&second_document, &second_scan)
                  && bib_parse_document(&second_document, &second_scan,
                                        &second_ast)
                  && bib_format_document_ordered(&second_document,
                                                 &second_scan, &second_ast,
                                                 &order, &entry_order,
                                                 &repeated, &diagnostic);
        if (matches) {
            matches = repeated.len == actual.len;
        }
        if (matches && actual.len > 0) {
            matches = memcmp64(actual.data, repeated.data, actual.len) == 0;
        }
        if (!matches) {
            error2("Repeated formatting changed the output.\n");
        }
    }
done_format:
    bib_ast_free(&second_ast);
    bib_scan_free(&second_scan);
    bib_field_order_free(&order);
    bib_field_order_free(&entry_order);
    str_free(&actual);
    str_free(&repeated);
    return matches;
}

static bool
bib_check_format_failure(BibDocument *document, BibScan *scan,
                         BibAst *ast, char *message,
                         char *sort_spec, int32 sort_spec_len) {
    BibFormatError diagnostic = {0};
    String output = {0};
    BibFieldOrder order = {0};
    BibFieldOrder entry_order = {0};
    bool success;

    success = (!sort_spec
               || bib_field_order_init(&entry_order, sort_spec, sort_spec_len))
        && !bib_format_document_ordered(document, scan, ast, &order,
                                        &entry_order, &output, &diagnostic);
    bib_field_order_free(&entry_order);
    if (!success || !diagnostic.message
            || !strequal(diagnostic.message, message) || output.len > 0) {
        error2("Unexpected format diagnostic: %s\n",
               diagnostic.message ? diagnostic.message : "(none)");
        success = false;
    }
    str_free(&output);
    return success;
}

static bool
bib_test_fixture(char *name) {
    char input_path[BIB_TEST_PATH_LIMIT];
    char expected_path[BIB_TEST_PATH_LIMIT];
    BibDocument document = {0};
    BibScan scan = {0};
    BibAst ast = {0};
    char *expected = NULL;
    char *diagnostic = NULL;
    char *format_diagnostic = NULL;
    char *order_spec = NULL;
    char *sort_spec = NULL;
    int32 sort_len = -1;
    int32 sort_alloc = 0;
    int32 order_len = -1;
    int32 order_alloc = 0;
    int32 expected_len;
    int32 diagnostic_len = -1;
    int32 diagnostic_alloc = 0;
    int32 format_diagnostic_len = -1;
    int32 format_diagnostic_alloc = 0;
    bool success;
    bool allow_overwidth;

    if (SNPRINTF(input_path, "tests/fixtures/%s", name) >= SIZEOF(input_path)) {
        error2("Fixture path too long: %s\n", name);
        return false;
    }

    if (SNPRINTF(expected_path, "tests/fixtures/%s.expected", name)
            >= SIZEOF(expected_path)) {
        error2("Expected path too long: %s\n", name);
        return false;
    }

    document.source_len = read_entire_file(input_path, &document.source);
    expected_len = read_entire_file(expected_path, &expected);
    if (document.source_len < 0 || expected_len < 0) {
        error2("Could not read fixture: %s\n", name);
        if (document.source_len >= 0) {
            free2(document.source, document.source_len + 1);
        }
        if (expected_len >= 0) {
            free2(expected, expected_len + 1);
        }
        return false;
    }

    if (SNPRINTF(expected_path, "tests/fixtures/%s.stderr.expected", name)
            >= SIZEOF(expected_path)) {
        error2("Diagnostic path too long: %s\n", name);
        success = false;
        goto done;
    }

    if (util_file_exists(expected_path)) {
        diagnostic_len = read_entire_file(expected_path, &diagnostic);
        diagnostic_alloc = diagnostic_len + 1;
        if (diagnostic_len <= 0) {
            error2("Could not read diagnostic: %s\n", name);
            success = false;
            goto done;
        }
        while (diagnostic_len > 0
                && (diagnostic[diagnostic_len - 1] == '\r'
                    || diagnostic[diagnostic_len - 1] == '\n')) {
            diagnostic[--diagnostic_len] = '\0';
        }
    }
    if (SNPRINTF(expected_path, "tests/fixtures/%s.format.stderr.expected",
                                name) >= SIZEOF(expected_path)) {
        error2("Format diagnostic path too long: %s\n", name);
        success = false;
        goto done;
    }
    if (util_file_exists(expected_path)) {
        format_diagnostic_len = read_entire_file(expected_path,
                                                 &format_diagnostic);
        format_diagnostic_alloc = format_diagnostic_len + 1;
        if (format_diagnostic_len <= 0) {
            error2("Could not read format diagnostic: %s\n", name);
            success = false;
            goto done;
        }
        while (format_diagnostic_len > 0
                && (format_diagnostic[format_diagnostic_len - 1] == '\r'
                    || format_diagnostic[format_diagnostic_len - 1] == '\n')) {
            format_diagnostic[--format_diagnostic_len] = '\0';
        }
    }
    if (SNPRINTF(expected_path, "tests/fixtures/%s.order", name)
            >= SIZEOF(expected_path)) {
        error2("Order path too long: %s\n", name);
        success = false;
        goto done;
    }
    if (util_file_exists(expected_path)) {
        order_len = read_entire_file(expected_path, &order_spec);
        order_alloc = order_len + 1;
        if (order_len <= 0) {
            error2("Could not read field order: %s\n", name);
            success = false;
            goto done;
        }
        while (order_len > 0 && (order_spec[order_len - 1] == '\r'
                                 || order_spec[order_len - 1] == '\n')) {
            order_spec[--order_len] = '\0';
        }
    }
    if (SNPRINTF(expected_path, "tests/fixtures/%s.sort", name)
            >= SIZEOF(expected_path)) {
        error2("Sort path too long: %s\n", name);
        success = false;
        goto done;
    }
    if (util_file_exists(expected_path)) {
        sort_len = read_entire_file(expected_path, &sort_spec);
        sort_alloc = sort_len + 1;
        if (sort_len <= 0) {
            error2("Could not read entry sort: %s\n", name);
            success = false;
            goto done;
        }
        while (sort_len > 0 && (sort_spec[sort_len - 1] == '\r'
                                 || sort_spec[sort_len - 1] == '\n')) {
            sort_spec[--sort_len] = '\0';
        }
    }
    if (SNPRINTF(expected_path, "tests/fixtures/%s.allow-overwidth", name)
            >= SIZEOF(expected_path)) {
        error2("Width exception path too long: %s\n", name);
        success = false;
        goto done;
    }
    allow_overwidth = util_file_exists(expected_path);
    if (allow_overwidth && format_diagnostic) {
        free2(format_diagnostic, format_diagnostic_alloc);
        format_diagnostic = NULL;
        format_diagnostic_len = -1;
    }
    success = bib_scan_document(&document, &scan);
    if (!success) {
        error2("Scanner rejected %s at byte %d: %s\n",
               name, scan.error_offset, scan.message);
    } else {
        success = bib_parse_document(&document, &scan, &ast);
        if (diagnostic) {
            if (success || ast.message == NULL
                    || !strequal(ast.message, diagnostic)) {
                error2("Unexpected parser result for %s\n", name);
                if (ast.message) {
                    error2("Parser diagnostic: %s\n", ast.message);
                }
                success = false;
            } else {
                success = true;
            }
        } else if (!success) {
            error2("Parser rejected %s at byte %d\n", name, ast.error_offset);
            error2("Parser diagnostic: %s\n", ast.message);
        } else {
            success = bib_check_ast(&document, &scan, &ast);
            if (success && format_diagnostic) {
                success = bib_check_format_failure(&document, &scan, &ast,
                                                   format_diagnostic,
                                                   sort_spec, sort_len);
            } else if (success
                       && (BEGINS_WITH(name, strlen32(name), "format_")
                            || BEGINS_WITH(name, strlen32(name), "wrap_")
                            || BEGINS_WITH(name, strlen32(name), "escape_")
                            || BEGINS_WITH(name, strlen32(name),
                                           "sort_")
                            || BEGINS_WITH(name, strlen32(name),
                                           "integration_"))) {
                success = bib_check_formatted_bytes(&document, &scan, &ast,
                                                    expected, expected_len,
                                                    order_spec, order_len,
                                                    sort_spec, sort_len,
                                                    allow_overwidth);
            } else if (success) {
                success = bib_check_scanned_bytes(&document, &scan,
                                                  expected, expected_len);
            }
            if (!success) {
                error2("AST or fixture output differs: %s\n", name);
            }
        }
    }
done:
    bib_ast_free(&ast);
    bib_scan_free(&scan);
    if (diagnostic_len >= 0) {
        free2(diagnostic, diagnostic_alloc);
    }
    if (format_diagnostic_len >= 0) {
        free2(format_diagnostic, format_diagnostic_alloc);
    }
    if (order_len >= 0) {
        free2(order_spec, order_alloc);
    }
    if (sort_len >= 0) {
        free2(sort_spec, sort_alloc);
    }
    free2(document.source, document.source_len + 1);
    free2(expected, expected_len + 1);
    return success;
}

int
main(void) {
    DirEntry *entries = NULL;
    int32 count = get_directory_entries("tests/fixtures", &entries);
    int32 passed = 0;
    int32 failed = 0;

    if (count < 0) {
        error2("Cannot list tests/fixtures\n");
        return EXIT_FAILURE;
    }

    for (int32 i = 0; i < count; i += 1) {
        char *name = entries[i].name;

        if (!ENDS_WITH(name, entries[i].name_len, ".bib")) {
            continue;
        }
        if (bib_test_fixture(name)) {
            fmt_printf("[bibformat] fixture %-32s PASS\n", name);
            passed += 1;
        } else {
            fmt_printf("[bibformat] fixture %-32s FAIL\n", name);
            failed += 1;
        }
    }

    free2(entries, count*SIZEOF(*entries));
    fmt_printf("%d fixtures passed, %d failed\n", passed, failed);
    return failed == 0 && passed > 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

#endif /* TEST_FIXTURES_C */
