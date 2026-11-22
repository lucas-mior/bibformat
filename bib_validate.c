#if !defined(BIB_VALIDATE_C)
#define BIB_VALIDATE_C

#include "cbase.h"
#include "bibformat.h"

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
    if (!bib_scan_document(&document, &scan)) {
        error2("Internal output scanner failure at byte %d: %s\n",
               scan.error_offset, scan.message);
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

#endif /* BIB_VALIDATE_C */
