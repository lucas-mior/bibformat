#if !defined(BIB_WRAP_C)
#define BIB_WRAP_C

#if !defined(TESTING_bib_wrap)
  #if defined(__INCLUDE_LEVEL__) && (__INCLUDE_LEVEL__ == 0)
  #define TESTING_bib_wrap 1
  #else
  #define TESTING_bib_wrap 0
  #endif
#endif

#include "cbase.h"
#include "bibformat.h"

#if TESTING_bib_wrap
#include "bib_escape.c"
#endif

#define BIB_WRAP_WIDTH 80
#define BIB_WRAP_INDENT 2

typedef struct BibWord {
    BibSpan range;
    int32 space_before;
    bool paragraph_before;
} BibWord;

static bool
bib_wrap_space(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

static int32
bib_wrap_after_group(char *source, int32 pos, int32 end, char opener,
                     char closer) {
    int32 depth = 0;

    for (int32 i = pos; i < end; i += 1) {
        if (source[i] == '\\' && i + 1 < end) {
            i += 1;
        } else if (source[i] == opener) {
            depth += 1;
        } else if (source[i] == closer) {
            depth -= 1;
            if (depth == 0) {
                return i + 1;
            }
        }
    }
    return -1;
}

static bool
bib_wrap_letter(char ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

static int32
bib_wrap_next_atom(char *source, int32 pos, int32 end) {
    char ch = source[pos];

    if (ch == '$') {
        int32 dollars = 1;

        if (pos + 1 < end && source[pos + 1] == '$') {
            dollars = 2;
        }
        for (int32 i = pos + dollars; i < end; i += 1) {
            if (source[i] == '\\' && i + 1 < end) {
                i += 1;
            } else if (source[i] == '$') {
                if (dollars == 1) {
                    return i + 1;
                }
                if (i + 1 < end && source[i + 1] == '$') {
                    return i + 2;
                }
            }
        }
        return end;
    }
    if (ch == '\\' && pos + 1 < end) {
        if (source[pos + 1] == '(' || source[pos + 1] == '[') {
            char closer = source[pos + 1] == '(' ? ')' : ']';

            for (int32 i = pos + 2; i + 1 < end; i += 1) {
                if (source[i] == '\\' && source[i + 1] == closer) {
                    return i + 2;
                }
            }
            return end;
        }
        if (bib_wrap_letter(source[pos + 1])) {
            int32 next = pos + 2;

            while (next < end && bib_wrap_letter(source[next])) {
                next += 1;
            }
            if (next < end && source[next] == '*') {
                next += 1;
            }
            while (next < end && (source[next] == '{'
                                     || source[next] == '[')) {
                char opener = source[next];
                char closer = opener == '{' ? '}' : ']';
                int32 after = bib_wrap_after_group(source, next, end,
                                                   opener, closer);

                if (after < 0) {
                    return end;
                }
                next = after;
            }
            return next;
        }
        return pos + 2;
    }
    return pos + 1;
}

static bool
bib_wrap_word_width(BibDocument *document, BibWord *word, int32 *width) {
    char *source = document->source;

    for (int32 i = word->range.start; i < word->range.end; i += 1) {
        if (source[i] == '\n' || source[i] == '\r' || source[i] == '\t') {
            return false;
        }
    }
    *width = utf8_width(source + word->range.start,
                        word->range.end - word->range.start);
    return true;
}

static bool
bib_wrap_fail(BibFormatError *diagnostic, int32 offset, char *message) {
    if (diagnostic) {
        diagnostic->offset = offset;
        diagnostic->message = message;
    }
    return false;
}

static void
bib_wrap_write_word(String *output, BibDocument *document, BibWord *word) {
    str_append(output, document->source + word->range.start,
               word->range.end - word->range.start);
    return;
}

static void
bib_wrap_indent(String *output) {
    str_append(output, "  ", BIB_WRAP_INDENT);
    return;
}

static bool
bib_wrap_literal(String *output, BibDocument *document, BibValuePart *part,
                 int32 *column, int32 suffix, bool force_multiline,
                 BibFormatError *diagnostic) {
    BibSpan content = part->range;
    BibWord *words = NULL;
    char *source = document->source;
    int32 pos;
    int32 space_count = 0;
    int32 newline_count = 0;
    int32 width = 2;
    int32 layers = 0;
    bool has_paragraph = false;
    bool can_inline = true;
    bool plain = true;
    int32 current;
    int32 brace_count;
    int32 indent;

    if (part->kind == BIB_VALUE_BARE) {
        int32 length = content.end - content.start;
        int32 part_width = utf8_width(document->source + content.start, length);

        if (*column + part_width + suffix > BIB_WRAP_WIDTH) {
            return bib_wrap_fail(diagnostic, content.start,
                                 "Unbreakable BibTeX value exceeds 80 columns");
        }
        str_append(output, document->source + content.start, length);
        *column += part_width;
        return true;
    }
    for (int32 i = content.start; i < content.end; i += 1) {
        if (bib_wrap_space(source[i]) && source[i] != ' ') {
            plain = false;
            break;
        }
    }
    if (plain && !force_multiline) {
        int32 raw_width = utf8_width(source + content.start,
                                     content.end - content.start);

        if (*column + raw_width + suffix <= BIB_WRAP_WIDTH) {
            str_append_byte(output, '{');
            str_append(output, source + content.start + 1,
                       content.end - content.start - 2);
            str_append_byte(output, '}');
            *column += raw_width;
            return true;
        }
    }
    content.start += 1;
    content.end -= 1;
    while (content.start < content.end) {
        while (content.start < content.end
                && bib_wrap_space(source[content.start])) {
            content.start += 1;
        }
        while (content.end > content.start
                && bib_wrap_space(source[content.end - 1])) {
            content.end -= 1;
        }
        if (content.start >= content.end || source[content.start] != '{') {
            break;
        }
        if (bib_wrap_after_group(source, content.start, content.end,
                                 '{', '}') != content.end) {
            break;
        }
        content.start += 1;
        content.end -= 1;
        layers += 1;
    }
    width += 2*layers;
    pos = content.start;
    while (pos < content.end) {
        BibWord word = {0};

        while (pos < content.end && bib_wrap_space(source[pos])) {
            if (source[pos] == '\n') {
                newline_count += 1;
            } else if (source[pos] == ' ') {
                space_count += 1;
            }
            pos += 1;
        }
        if (pos == content.end) {
            break;
        }
        word.range.start = pos;
        word.paragraph_before = newline_count >= 2;
        word.space_before = space_count >= 2 && newline_count == 0 ? 2 : 1;
        if (ARRAY_LEN(words) == 0) {
            word.space_before = 0;
            word.paragraph_before = false;
        }
        while (pos < content.end && !bib_wrap_space(source[pos])) {
            pos = bib_wrap_next_atom(source, pos, content.end);
        }
        word.range.end = pos;
        ARRAY_PUSH(words, word);
        space_count = 0;
        newline_count = 0;
    }
    for (int32 i = 0; i < ARRAY_LEN(words); i += 1) {
        int32 word_width;

        if (!bib_wrap_word_width(document, &words[i], &word_width)) {
            can_inline = false;
        } else {
            width += word_width + words[i].space_before;
        }
        if (words[i].paragraph_before) {
            has_paragraph = true;
        }
    }
    if (!force_multiline && can_inline && !has_paragraph
            && *column + width + suffix <= BIB_WRAP_WIDTH) {
        for (int32 j = 0; j <= layers; j += 1) {
            str_append_byte(output, '{');
        }
        for (int32 i = 0; i < ARRAY_LEN(words); i += 1) {
            if (words[i].space_before > 0) {
                for (int32 j = 0; j < words[i].space_before; j += 1) {
                    str_append_byte(output, ' ');
                }
            }
            bib_wrap_write_word(output, document, &words[i]);
        }
        for (int32 j = 0; j <= layers; j += 1) {
            str_append_byte(output, '}');
        }
        *column += width;
        ARRAY_FREE(words);
        return true;
    }
    brace_count = layers + 1;
    if (!force_multiline && ARRAY_LEN(words) > 0) {
        int32 first_width = 0;
        int32 end_width = ARRAY_LEN(words) == 1 ? brace_count + suffix : 0;

        if (bib_wrap_word_width(document, &words[0], &first_width)
                && *column + brace_count + first_width + end_width
                   > BIB_WRAP_WIDTH) {
            str_append_byte(output, '\n');
            bib_wrap_indent(output);
            *column = BIB_WRAP_INDENT;
        }
    }
    indent = BIB_WRAP_INDENT + brace_count;
    if (force_multiline) {
        indent = *column + brace_count;
    }
    if (*column + brace_count > BIB_WRAP_WIDTH) {
        ARRAY_FREE(words);
        return bib_wrap_fail(diagnostic, part->range.start,
                             "BibTeX field prefix exceeds 80 columns");
    }
    for (int32 j = 0; j < brace_count; j += 1) {
        str_append_byte(output, '{');
    }
    current = *column + brace_count;
    for (int32 i = 0; i < ARRAY_LEN(words); i += 1) {
        int32 word_width;
        int32 spaces = i == 0 || current == indent ? 0 : words[i].space_before;
        int32 reserve = i + 1 == ARRAY_LEN(words) ? brace_count + suffix : 0;

        if (!bib_wrap_word_width(document, &words[i], &word_width)) {
            int32 offset = words[i].range.start;

            ARRAY_FREE(words);
            return bib_wrap_fail(diagnostic, offset,
                                 "Cannot wrap a multiline protected TeX group");
        }
        if (word_width + indent + reserve > BIB_WRAP_WIDTH) {
            int32 offset = words[i].range.start;

            ARRAY_FREE(words);
            return bib_wrap_fail(diagnostic, offset,
                                 "Unbreakable TeX token exceeds 80 columns");
        }
        if (words[i].paragraph_before && i > 0) {
            str_append(output, "\n\n", 2);
            for (int32 j = 0; j < indent; j += 1) {
                str_append_byte(output, ' ');
            }
            current = indent;
            spaces = 0;
        } else if (current + spaces + word_width + reserve > BIB_WRAP_WIDTH) {
            str_append_byte(output, '\n');
            for (int32 j = 0; j < indent; j += 1) {
                str_append_byte(output, ' ');
            }
            current = indent;
            spaces = 0;
        }
        for (int32 j = 0; j < spaces; j += 1) {
            str_append_byte(output, ' ');
        }
        bib_wrap_write_word(output, document, &words[i]);
        current += spaces + word_width;
    }
    for (int32 j = 0; j < brace_count; j += 1) {
        str_append_byte(output, '}');
    }
    *column = current + brace_count;
    ARRAY_FREE(words);
    return true;
}

static bool
bib_wrap_value(String *output, BibDocument *document, BibValue *value,
               int32 column, int32 suffix, bool escape_percent,
               bool force_multiline, BibFormatError *diagnostic) {
    for (int32 i = 0; i < ARRAY_LEN(value->parts); i += 1) {
        BibValuePart *part = &value->parts[i];
        BibValuePart safe_part = *part;
        BibDocument safe_document = *document;
        String escaped = {0};
        int32 next_suffix = i + 1 == ARRAY_LEN(value->parts) ? suffix : 2;

        if (escape_percent && part->kind != BIB_VALUE_BARE) {
            bib_escape_part(&escaped, document, part);
            safe_document.source = escaped.data;
            safe_document.source_len = escaped.len;
            safe_part.range = (BibSpan){0, escaped.len};
        }
        if (i > 0) {
            String lookahead = {0};
            BibFormatError ignored = {0};
            int32 peek_column = column + 3;
            bool fits = bib_wrap_literal(&lookahead, &safe_document, &safe_part,
                                         &peek_column, next_suffix, false,
                                         &ignored);

            bool same_line = fits && lookahead.len > 0
                             && lookahead.data[0] != '\n';

            str_free(&lookahead);
            if (same_line && column + 3 <= BIB_WRAP_WIDTH) {
                str_append(output, " # ", 3);
                column += 3;
            } else {
                str_append(output, " #\n", 3);
                bib_wrap_indent(output);
                column = BIB_WRAP_INDENT;
            }
        }
        if (!bib_wrap_literal(output, &safe_document, &safe_part,
                              &column, next_suffix, force_multiline && i == 0,
                              diagnostic)) {
            if (escaped.data && diagnostic && diagnostic->message) {
                int32 original = bib_escape_source_offset(document, part,
                                                          &escaped,
                                                          diagnostic->offset);

                diagnostic->offset = original;
            }
            str_free(&escaped);
            return false;
        }
        str_free(&escaped);
    }
    return true;
}

#if TESTING_bib_wrap
#define CBASE_IMPLEMENT 1
#include "cbase.h"

int
main(void) {
    char input[] = "{{Short Protected Title}}";
    char expected[] = "{{Short Protected Title}}";
    BibDocument document = {input, SIZEOF(input) - 1};
    BibValue value = {0};
    BibValuePart part = {0};
    BibFormatError diagnostic = {0};
    String output = {0};

    part.kind = BIB_VALUE_BRACED;
    part.range = (BibSpan){0, SIZEOF(input) - 1};
    ARRAY_PUSH(value.parts, part);
    ASSERT(bib_wrap_value(&output, &document, &value, 24, 1, false, false,
                          &diagnostic));
    ASSERT_EQ(output.len, SIZEOF(expected) - 1);
    ASSERT(memcmp64(output.data, expected, output.len) == 0);
    ASSERT(!bib_escape_is_url(&document, (BibSpan){1, 6}));
    str_clear(&output);
    ASSERT(bib_wrap_value(&output, &document, &value, 24, 1, false, false,
                          &diagnostic));
    ASSERT_EQ(output.len, SIZEOF(expected) - 1);
    str_free(&output);
    ARRAY_FREE(value.parts);
    return 0;
}
#endif /* TESTING_bib_wrap */
#endif /* BIB_WRAP_C */
