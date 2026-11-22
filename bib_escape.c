#if !defined(BIB_ESCAPE_C)
#define BIB_ESCAPE_C

#if !defined(TESTING_bib_escape)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_escape 1
  #else
  #define TESTING_bib_escape 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"

static bool
bib_escape_name(char *source, int32 start, int32 end, char *name) {
    int32 length = strlen32(name);

    if (end - start != length) {
        return false;
    }
    for (int32 i = 0; i < length; i += 1) {
        char ch = source[start + i];

        if (ch >= 'A' && ch <= 'Z') {
            ch += 'a' - 'A';
        }
        if (ch != name[i]) {
            return false;
        }
    }
    return true;
}

static bool
bib_escape_is_url(BibDocument *document, BibSpan name) {
    char *source = document->source;

    return bib_escape_name(source, name.start, name.end, "url")
           || bib_escape_name(source, name.start, name.end, "doi")
           || bib_escape_name(source, name.start, name.end, "file");
}

static bool
bib_escape_command(char *source, int32 start, int32 end, char *name) {
    int32 length = strlen32(name);
    int32 after = start + length + 1;

    if (after > end || source[start] != '\\') {
        return false;
    }
    for (int32 i = 0; i < length; i += 1) {
        if (source[start + 1 + i] != name[i]) {
            return false;
        }
    }
    return after == end || source[after] < 'A'
           || (source[after] > 'Z' && source[after] < 'a')
           || source[after] > 'z';
}

static int32
bib_escape_group_end(char *source, int32 start, int32 end,
                     char open, char close) {
    int32 depth = 0;

    if (start >= end || source[start] != open) {
        return -1;
    }
    for (int32 i = start; i < end; i += 1) {
        if (source[i] == '\\' && i + 1 < end) {
            i += 1;
        } else if (source[i] == open) {
            depth += 1;
        } else if (source[i] == close) {
            depth -= 1;
            if (depth == 0) {
                return i + 1;
            }
        }
    }
    return -1;
}

static int32
bib_escape_command_arg(char *source, int32 start, int32 end,
                       int32 name_len, bool optional) {
    int32 pos = start + name_len + 1;
    int32 after;

    if (pos < end && source[pos] == '*') {
        pos += 1;
    }
    while (pos < end && (source[pos] == ' ' || source[pos] == '\t')) {
        pos += 1;
    }
    if (optional && pos < end && source[pos] == '[') {
        after = bib_escape_group_end(source, pos, end, '[', ']');
        if (after < 0) {
            return -1;
        }
        pos = after;
        while (pos < end && (source[pos] == ' ' || source[pos] == '\t')) {
            pos += 1;
        }
    }
    return bib_escape_group_end(source, pos, end, '{', '}');
}

static int32
bib_escape_verbatim_end(char *source, int32 start, int32 end,
                        int32 name_len, bool optional) {
    int32 pos = start + name_len + 1;
    int32 after;
    char delimiter;

    if (pos < end && source[pos] == '*') {
        pos += 1;
    }
    if (optional && pos < end && source[pos] == '[') {
        after = bib_escape_group_end(source, pos, end, '[', ']');
        if (after < 0) {
            return -1;
        }
        pos = after;
    }
    if (pos >= end || source[pos] == '\n' || source[pos] == '\r') {
        return -1;
    }
    delimiter = source[pos];
    for (int32 i = pos + 1; i < end; i += 1) {
        if (source[i] == '\n' || source[i] == '\r') {
            return -1;
        }
        if (source[i] == delimiter) {
            return i + 1;
        }
    }
    return -1;
}

static int32
bib_escape_protected_end(char *source, int32 start, int32 end) {
    if (bib_escape_command(source, start, end, "url")) {
        int32 after = bib_escape_command_arg(source, start, end, 3, false);

        return after < 0 ? end : after;
    }
    if (bib_escape_command(source, start, end, "path")) {
        int32 after = bib_escape_command_arg(source, start, end, 4, false);

        return after < 0 ? end : after;
    }
    if (bib_escape_command(source, start, end, "nolinkurl")) {
        int32 after = bib_escape_command_arg(source, start, end, 9, false);

        return after < 0 ? end : after;
    }
    if (bib_escape_command(source, start, end, "href")) {
        int32 after = bib_escape_command_arg(source, start, end, 4, true);

        return after < 0 ? end : after;
    }
    if (bib_escape_command(source, start, end, "verb")) {
        int32 after = bib_escape_verbatim_end(source, start, end, 4, false);

        return after < 0 ? end : after;
    }
    if (bib_escape_command(source, start, end, "lstinline")) {
        int32 after = bib_escape_verbatim_end(source, start, end, 9, true);

        return after < 0 ? end : after;
    }
    return -1;
}

static void
bib_escape_part(String *output, BibDocument *document, BibValuePart *part) {
    char *source = document->source;
    int32 end = part->range.end;
    int32 slashes = 0;

    for (int32 i = part->range.start; i < end; i += 1) {
        int32 protected_end = -1;

        if (source[i] == '\\' && slashes%2 == 0) {
            protected_end = bib_escape_protected_end(source, i, end);
        }
        if (protected_end > i) {
            str_append(output, source + i, protected_end - i);
            i = protected_end - 1;
            slashes = 0;
            continue;
        }
        if (source[i] == '%' && slashes%2 == 0) {
            str_append_byte(output, '\\');
        }
        str_append_byte(output, source[i]);
        slashes = source[i] == '\\' ? slashes + 1 : 0;
    }
    return;
}

static int32
bib_escape_source_offset(BibDocument *document, BibValuePart *part,
                         String *escaped, int32 target) {
    int32 source_pos = part->range.start;
    int32 escaped_pos = 0;

    while (escaped_pos < target && source_pos < part->range.end) {
        if (escaped->data[escaped_pos] == '\\'
                && escaped_pos + 1 < escaped->len
                && escaped->data[escaped_pos + 1] == '%'
                && document->source[source_pos] == '%') {
            escaped_pos += 1;
        }
        escaped_pos += 1;
        source_pos += 1;
    }
    return source_pos;
}

#if TESTING_bib_escape
#define CBASE_IMPLEMENT 1
#include "cbase.h"

int
main(void) {
    char input[] = "{60% and 40\\% and 20\\\\%}";
    char expected[] = "{60\\% and 40\\% and 20\\\\\\%}";
    BibDocument document = {input, SIZEOF(input) - 1};
    BibValuePart part = {0};
    String escaped = {0};

    part.range = (BibSpan){0, SIZEOF(input) - 1};
    part.kind = BIB_VALUE_BRACED;
    ASSERT(!bib_escape_is_url(&document, (BibSpan){1, 4}));
    bib_escape_part(&escaped, &document, &part);
    ASSERT_EQ(bib_escape_source_offset(&document, &part, &escaped, 5), 4);
    ASSERT_EQ(escaped.len, SIZEOF(expected) - 1);
    ASSERT(memcmp64(escaped.data, expected, escaped.len) == 0);
    str_free(&escaped);
    return 0;
}
#endif /* TESTING_bib_escape */

#endif /* BIB_ESCAPE_C */
