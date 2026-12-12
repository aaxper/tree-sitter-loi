#include "tree_sitter/alloc.h"
#include "tree_sitter/parser.h"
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
    char indent_string[MAX_INDENT_LEN];
};

void *tree_sitter_loi_external_scanner_create() {
    return ts_calloc(1, sizeof(struct Scanner));
}

void tree_sitter_loi_external_scanner_destroy(void *payload) {
    ts_free(payload);
}

unsigned tree_sitter_loi_external_scanner_serialize(void *payload, char *buffer) {
    memcpy(buffer, payload, sizeof(struct Scanner));
    return sizeof(struct Scanner);
}

void tree_sitter_loi_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    // Before parsing, tree-sitter calls deserialize with an empty buffer; reset the scanner in this case
    if (length == sizeof(struct Scanner)) memcpy(payload, buffer, sizeof(struct Scanner));
    else memset(payload, 0, sizeof(struct Scanner));
}

static void skip_whitespace(TSLexer *lexer) {
    while (lexer->lookahead == ' ' || lexer->lookahead == '\t') lexer->advance(lexer, true);
}

static void skip_comments(TSLexer *lexer) {
    while (lexer->lookahead == '#') {
        int32_t prev = '#';
        lexer->advance(lexer, true);
        bool is_block = lexer->lookahead == '[';
        while (is_block ? (prev != ']' || lexer->lookahead != '#') : lexer->lookahead != '\n') {
            prev = lexer->lookahead;
            lexer->advance(lexer, true);
            if (lexer->eof(lexer)) return;
        }
        if (is_block) lexer->advance(lexer, true);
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
        }

        skip_comments_and_whitespace(lexer);
        if (lexer->eof(lexer)) return false;

        if (lexer->lookahead == '\n') {
            lexer->advance(lexer, true);
            continue;
        }

        memcpy(scanner->indent_string, buffer, buffer_index);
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

    while (lexer->lookahead == scanner->indent_string[match_index]) {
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
        if (scanner->indent_length == 0) {
            // If indent_depth isn't 0, there's a serialization error and we can't safely capture anything
            if (scanner->indent_depth != 0) return false;
            return capture_indent(scanner, lexer);
        }
        // Loop until a non-blank line is found
        bool found_newline = false;
        while (true) {
            // Indent is already set; match as many levels as possible
            uint64_t match_depth = match_indents(scanner, lexer);
            skip_comments_and_whitespace(lexer);

            if (lexer->lookahead == '\n') {
                lexer->advance(lexer, true);
                found_newline = true;
                continue;
            }

            if (!found_newline) break;

            // Check if indentation changed, and if so, return appropriate INDENT or DEDENT token
            if (valid_symbols[DEDENT] && match_depth < scanner->indent_depth) {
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
            return lexer->eof(lexer) || strchr("+-*/%^&|~<>=.,:;", lexer->lookahead) == NULL;
        }

        return false;
    }

    // No valid symbols
    return false;
}
