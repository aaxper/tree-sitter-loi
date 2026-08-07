#include "tree_sitter/alloc.h"
#include "tree_sitter/parser.h"
#include <stdio.h>
#include <string.h>

#define MAX_INDENT_LEN 16

enum TokenType {
    INDENT,
    DEDENT,
    LINEBREAK
};

struct Scanner {
    uint64_t indent_depth;
    uint64_t indent_length;
    char *indent_string;
};

void *tree_sitter_loi_external_scanner_create() {
    struct Scanner *scanner = (struct Scanner *)ts_malloc(sizeof(struct Scanner));
    if (!scanner) return NULL;
    scanner->indent_depth = 0;
    scanner->indent_length = 0;
    scanner->indent_string = NULL;
    return scanner;
}

void tree_sitter_loi_external_scanner_destroy(void *payload) {
    struct Scanner *scanner = (struct Scanner *)payload;
    ts_free(scanner->indent_string);
    ts_free(scanner);
}

// Serialization uses the first 8 bytes for indent_depth, the next 8 bytes for indent_length, and appends indent_string to the end
unsigned tree_sitter_loi_external_scanner_serialize(void *payload, char *buffer) {
    struct Scanner *scanner = (struct Scanner *)payload;

    // Write data to buffer
    *(uint64_t *)buffer = scanner->indent_depth;
    buffer += sizeof(uint64_t);

    *(uint64_t *)buffer = scanner->indent_length;
    buffer += sizeof(uint64_t);

    // Check if indent_string is empty before attempting to copy from it
    if (scanner->indent_string == NULL) {
        buffer[0] = '\0';
        return sizeof(uint64_t) * 2 + 1;
    }
    strncpy((char *)buffer, scanner->indent_string, MAX_INDENT_LEN);

    // Return total number of bytes written, including null terminator
    return sizeof(uint64_t) * 2 + strlen(scanner->indent_string) + 1;
}

void tree_sitter_loi_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    struct Scanner *scanner = (struct Scanner *)payload;

    // Free old indent_string if it exists, as recommended by tree-sitter documentation
    if (scanner->indent_string) {
        ts_free(scanner->indent_string);
    }

    // Before parsing, tree-sitter calls deserialize with am empty buffer; reset the scanner in this case
    if (length == 0) {
        scanner->indent_depth = 0;
        scanner->indent_length = 0;
        scanner->indent_string = NULL;
        return;
    }

    // Read data from buffer
    scanner->indent_depth = *(uint64_t *)buffer;
    buffer += sizeof(uint64_t);

    scanner->indent_length = *(uint64_t *)buffer;
    buffer += sizeof(uint64_t);

    // Ensure indent_string is not empty before attempting to copy from it
    if (buffer[0] == '\0') {
        scanner->indent_string = NULL;
        return;
    }

    scanner->indent_string = ts_malloc(strlen((char *)buffer) + 1);
    if (!scanner->indent_string) return;
    strncpy(scanner->indent_string, (char *)buffer, strlen((char *)buffer) + 1);
}

static void skip_whitespace(TSLexer *lexer) {
    while (lexer->lookahead == ' ' || lexer->lookahead == '\t') {
        lexer->advance(lexer, true);
        if (lexer->eof(lexer)) return;
    }
}

static void skip_comments(TSLexer *lexer) {
    while (lexer->lookahead == '#') {
        lexer->advance(lexer, true);
        if (lexer->lookahead != '[') {
            // Line comment; consume remainder of line
            while (lexer->lookahead != '\n' && !lexer->eof(lexer)) lexer->advance(lexer, true);
            break;
        }

        // Consume inline comment (until "]#" is matched)
        while (lexer->lookahead != '#') {
            while (lexer->lookahead != ']') {
                lexer->advance(lexer, true);
                if (lexer->eof(lexer)) return;
            }
            // Consume ']'
            lexer->advance(lexer, true);
            if (lexer->eof(lexer)) return;
        }
        // Consume '#'
        lexer->advance(lexer, true);
    }
}

static void skip_comments_and_whitespace(TSLexer *lexer) {
    skip_whitespace(lexer);
    while (lexer->lookahead == '#') {
        skip_comments(lexer);
        skip_whitespace(lexer);
    }
}

static bool capture_indent(struct Scanner *scanner, TSLexer *lexer) {
    // Loop until a non-blank line is found
    while (true) {
        // Store whitespace encountered in buffer to avoid setting indent_string if the line ends up being empty
        // Indent patterns larger than MAX_INDENT_LEN will be truncated
        char buffer[MAX_INDENT_LEN];
        uint8_t buffer_index = 0;

        while (lexer->lookahead == ' ' || lexer->lookahead == '\t') {
            if (buffer_index < MAX_INDENT_LEN - 1) buffer[buffer_index++] = lexer->lookahead;
            lexer->advance(lexer, true);
            if (lexer->eof(lexer)) return false;
        }

        skip_comments_and_whitespace(lexer);

        if (lexer->lookahead == '\n') {
            lexer->advance(lexer, true);
            if (lexer->eof(lexer)) return false;
            continue;
        }

        // Set indent_string and indent_length
        scanner->indent_string = ts_malloc(buffer_index + 1);
        if (!scanner->indent_string) return false;
        memcpy(scanner->indent_string, buffer, buffer_index);
        scanner->indent_string[buffer_index] = '\0';
        scanner->indent_length = buffer_index;

        // Successfully matched an INDENT token
        scanner->indent_depth++;
        lexer->result_symbol = INDENT;
        return true;
    }
}

static uint64_t match_indents(struct Scanner *scanner, TSLexer *lexer) {
    uint64_t match_depth = 0;
    uint8_t match_index = 0;

    while (!lexer->eof(lexer) && lexer->lookahead == scanner->indent_string[match_index]) {
        lexer->advance(lexer, true);
        match_index++;

        if (match_index == scanner->indent_length) {
            match_depth++;
            match_index = 0;
            skip_comments(lexer);
        }
    }
    return match_depth;
}

bool tree_sitter_loi_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    struct Scanner *scanner = (struct Scanner *)payload;

    // Ensure that whitespace isn't consumed to avoid issues with dedents
    lexer->mark_end(lexer);

    if (valid_symbols[INDENT] || valid_symbols[DEDENT]) {
        // If indent_string is unset, then no indent has been encountered so far, so we need to capture it
        if (!scanner->indent_string) {
            // If indent_depth isn't 0, there's a serialization error and we can't safely capture anything
            if (scanner->indent_depth != 0) return false;
            return capture_indent(scanner, lexer);
        }
        // Loop until a non-blank line is found
        while (true) {
            // Indent is already set; match as many levels as possible
            uint64_t match_depth = match_indents(scanner, lexer);
            skip_comments_and_whitespace(lexer);

            if (lexer->lookahead == '\n') {
                lexer->advance(lexer, true);
                continue;
            }

            // Check if indentation changed, and if so, return appropriate INDENT or DEDENT token
            if (valid_symbols[DEDENT] && scanner->indent_depth > 0 && (lexer->eof(lexer) || match_depth < scanner->indent_depth)) {
                scanner->indent_depth--;
                lexer->result_symbol = DEDENT;
                return true;
            } else if (valid_symbols[INDENT] && match_depth > scanner->indent_depth) {
                scanner->indent_depth++;
                lexer->result_symbol = INDENT;
                return true;
            }
            break;
        }
    }

    if (valid_symbols[LINEBREAK]) {
        lexer->result_symbol = LINEBREAK;

        skip_comments_and_whitespace(lexer);
        if (lexer->eof(lexer)) return true;

        if (lexer->lookahead == '\n') {
            lexer->advance(lexer, true);
            skip_comments_and_whitespace(lexer);
            // Matched LINEBREAK if eof or if character is not an operator that cannot start a line
            return lexer->eof(lexer) || strchr("+-*/%^<>=.,:;", lexer->lookahead) == NULL;
        }

        return false;
    }

    // No valid symbols
    return false;
}
