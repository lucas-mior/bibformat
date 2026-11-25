#if !defined(BIBFORMAT_H)
#define BIBFORMAT_H

#include "cbase.h"

#define BIB_UTF8_BOM_LEN 3

typedef struct BibOptions {
    char *input_path;
    char *output_path;
    char *field_order;
    char *entry_order;

    int32 input_path_len;
    int32 output_path_len;
    int32 field_order_len;
    int32 entry_order_len;

    bool in_place;
    bool check_only;
    bool show_help;
    bool extract_dois;
} BibOptions;

typedef struct BibSpan {
    int32 start;
    int32 end;
} BibSpan;

enum BibSectionKind {
    BIB_SECTION_TEXT,
    BIB_SECTION_COMMENT,
    BIB_SECTION_ENTRY,
    BIB_SECTION_STRING,
    BIB_SECTION_PREAMBLE,
    BIB_SECTION_AT_COMMENT,
};

typedef struct BibSection {
    BibSpan range;
    BibSpan type;
    BibSpan body;
    enum BibSectionKind kind;
    char opener;
} BibSection;

typedef struct BibScan {
    BibSection *sections;
    char *message;
    int32 error_offset;
    BibSpan error_key;
} BibScan;

enum BibValueKind {
    BIB_VALUE_BRACED,
    BIB_VALUE_QUOTED,
    BIB_VALUE_BARE,
};

typedef struct BibValuePart {
    BibSpan range;
    enum BibValueKind kind;
} BibValuePart;

typedef struct BibValue {
    BibSpan range;
    BibValuePart *parts;
} BibValue;

typedef struct BibField {
    BibSpan range;
    BibSpan name;
    BibValue value;
} BibField;

typedef struct BibEntry {
    int32 section_index;
    BibSpan key;
    BibField *fields;
    BibValue special_value;
} BibEntry;

typedef struct BibAst {
    BibEntry *entries;
    char *message;
    int32 error_offset;
    BibSpan error_key;
} BibAst;

typedef struct BibFormatError {
    char *message;
    int32 offset;
    // Set by byte validation for a prohibited non-NUL control character.
    // Only meaningful after calling bib_validate_input_bytes().
    uint32 control_rune;
} BibFormatError;

typedef struct BibDocument {
    char *source;
    int32 source_len;
} BibDocument;

bool bib_validate_input_bytes(BibDocument *document,
                              BibFormatError *diagnostic);
// Requires successful byte validation and scanning of the same document.
bool bib_validate_input_structure(BibDocument *document, BibScan *scan,
                                  BibFormatError *diagnostic);
// Section ranges use original byte offsets and exclude an initial UTF-8 BOM.
bool bib_scan_document(BibDocument *document, BibScan *scan);
void bib_scan_free(BibScan *scan);
bool bib_parse_document(BibDocument *document, BibScan *scan, BibAst *ast);
void bib_ast_free(BibAst *ast);
bool bib_format_document(BibDocument *document, BibScan *scan, BibAst *ast,
                         String *output, BibFormatError *diagnostic);

#endif /* BIBFORMAT_H */
