#if !defined(BIB_COMMENT_C)
#define BIB_COMMENT_C

#include "cbase.h"
#include "bibformat.h"

#define BIB_COMMENT_WIDTH 80

static bool
bib_comment_space(char ch) {
    return ch == ' ' || ch == '\t';
}

static int32
bib_comment_columns(char *text, int32 length, int32 column) {
    int32 pos = 0;

    while (pos < length) {
        uint32 rune = 0;
        int32 bytes;

        if (text[pos] == '\t') {
            column += 8 - column % 8;
            pos += 1;
            continue;
        }
        bytes = utf8_decode(text + pos, length - pos, &rune);
        if (bytes <= 0) {
            bytes = 1;
            column += 1;
        } else {
            column += utf8_char_width(rune);
        }
        pos += bytes;
    }
    return column;
}

static void
bib_comment_line(String *output, int32 indent, bool space_after, bool crlf) {
    str_append(output, crlf ? "\r\n" : "\n", crlf ? 2 : 1);
    for (int32 i = 0; i < indent; i += 1) {
        str_append_byte(output, ' ');
    }
    str_append_byte(output, '%');
    if (space_after) {
        str_append_byte(output, ' ');
    }
    return;
}

static bool
bib_comment_write(String *output, BibDocument *document, BibSpan span,
                  int32 continuation_indent, BibFormatError *diagnostic) {
    char *source = document->source;
    int32 end = span.end;
    int32 pos = span.start + 1;
    int32 line_start = output->len;
    int32 column;
    int32 first_width;
    bool only_indent = true;
    bool crlf = false;

    while (line_start > 0 && output->data[line_start - 1] != '\n') {
        line_start -= 1;
    }
    column = 0;
    if (output->len > line_start) {
        column = bib_comment_columns(output->data + line_start,
                                     output->len - line_start, 0);
    }
    for (int32 i = line_start; i < output->len; i += 1) {
        if (!bib_comment_space(output->data[i])
                && output->data[i] != '\r') {
            only_indent = false;
            break;
        }
    }

    if (end > span.start && source[end - 1] == '\n') {
        end -= 1;
        if (end > span.start && source[end - 1] == '\r') {
            end -= 1;
            crlf = true;
        }
    }
    first_width = bib_comment_columns(source + span.start,
                                      end - span.start, column);
    if (first_width <= BIB_COMMENT_WIDTH) {
        str_append(output, source + span.start, span.end - span.start);
        return true;
    }
    if (column >= BIB_COMMENT_WIDTH) {
        return bib_wrap_fail(diagnostic, span.start,
                             "Comment prefix exceeds 80 columns");
    }
    if (only_indent) {
        continuation_indent = column;
    }
    if (continuation_indent + 2 >= BIB_COMMENT_WIDTH) {
        return bib_wrap_fail(diagnostic, span.start,
                             "Comment indentation exceeds 80 columns");
    }
    str_append_byte(output, '%');
    column += 1;
    while (pos < end) {
        int32 gap_start = pos;
        int32 word_start;
        int32 word_end;
        int32 target;

        while (pos < end && bib_comment_space(source[pos])) {
            pos += 1;
        }
        word_start = pos;
        while (pos < end && !bib_comment_space(source[pos])) {
            pos += 1;
        }
        word_end = pos;
        if (word_start == word_end) {
            break;
        }
        target = bib_comment_columns(source + gap_start,
                                     word_end - gap_start, column);
        if (target > BIB_COMMENT_WIDTH && column > continuation_indent + 2) {
            bib_comment_line(output, continuation_indent, true, crlf);
            column = continuation_indent + 2;
        } else if (word_start > gap_start) {
            int32 gap_column = bib_comment_columns(source + gap_start,
                                                   word_start - gap_start,
                                                   column);

            if (gap_column > BIB_COMMENT_WIDTH) {
                str_append_byte(output, ' ');
                column += 1;
            } else {
                str_append(output, source + gap_start, word_start - gap_start);
                column = gap_column;
            }
        }
        while (word_start < word_end) {
            uint32 rune = 0;
            int32 bytes = utf8_decode(source + word_start,
                                      word_end - word_start, &rune);
            int32 width;

            if (bytes <= 0) {
                bytes = 1;
                width = 1;
            } else {
                width = utf8_char_width(rune);
            }
            if (column + width > BIB_COMMENT_WIDTH) {
                bib_comment_line(output, continuation_indent, false, crlf);
                column = continuation_indent + 1;
            }
            str_append(output, source + word_start, bytes);
            column += width;
            word_start += bytes;
        }
    }
    str_append(output, source + end, span.end - end);
    return true;
}

#endif /* BIB_COMMENT_C */
