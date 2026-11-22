#if !defined(BIBFORMAT_H)
#define BIBFORMAT_H

#include "cbase.h"

typedef struct BibOptions {
    char *input_path;
    char *output_path;
    bool show_help;
} BibOptions;

typedef struct BibDocument {
    char *source;
    int32 source_len;
} BibDocument;

#endif /* BIBFORMAT_H */
