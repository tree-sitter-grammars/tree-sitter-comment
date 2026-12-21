// External scanner for comment tags.
//
// Recognizes the name of a tag like `TODO:`, `TODO(user):` or `TODO (user):`.
// Only the name is part of the token; the user and the colon are lexed by the
// grammar, but the scanner looks ahead to check that the tag is well formed.

#include "tree_sitter/parser.h"

#include <stdbool.h>
#include <stdint.h>

enum TokenType {
  NAME,
  INVALID_TOKEN,
};

static inline bool is_upper(int32_t c) { return c >= 'A' && c <= 'Z'; }

static inline bool is_digit(int32_t c) { return c >= '0' && c <= '9'; }

static inline bool is_newline(int32_t c) { return c == '\n' || c == '\r'; }

static inline bool is_space(int32_t c) {
  return c == ' ' || c == '\f' || c == '\t' || c == '\v' || is_newline(c);
}

static inline bool is_blank(int32_t c) { return is_space(c) && !is_newline(c); }

// Characters allowed inside (but not at the start or end of) a tag name.
static inline bool is_internal_char(int32_t c) { return c == '-' || c == '_'; }

// Scans the name of a tag, which can be of the form:
//  - TODO:
//  - TODO: text
//  - TODO(user):
//  - TODO(user): text
//  - TODO (user): text
static bool scan_name(TSLexer *lexer) {
  int32_t previous = lexer->lookahead;
  lexer->advance(lexer, false);

  while (is_upper(lexer->lookahead) || is_digit(lexer->lookahead) ||
         is_internal_char(lexer->lookahead)) {
    previous = lexer->lookahead;
    lexer->advance(lexer, false);
  }
  // The name ends here, but keep looking ahead to check that the tag is valid.
  lexer->mark_end(lexer);

  // It can't end with an internal char.
  if (is_internal_char(previous)) {
    return false;
  }

  // The optional user is `\s*(...)`; it must be non-empty and on one line.
  if (is_blank(lexer->lookahead) || lexer->lookahead == '(') {
    while (is_blank(lexer->lookahead)) {
      lexer->advance(lexer, false);
    }
    if (lexer->lookahead != '(') {
      return false;
    }
    lexer->advance(lexer, false);

    unsigned user_length = 0;
    while (lexer->lookahead != ')') {
      if (is_newline(lexer->lookahead) || lexer->eof(lexer)) {
        return false;
      }
      lexer->advance(lexer, false);
      user_length++;
    }
    if (user_length == 0) {
      return false;
    }
    lexer->advance(lexer, false);
  }

  // It must end with `:` followed by whitespace.
  if (lexer->lookahead != ':') {
    return false;
  }
  lexer->advance(lexer, false);
  if (!is_space(lexer->lookahead) && !lexer->eof(lexer)) {
    return false;
  }

  lexer->result_symbol = NAME;
  return true;
}

void *tree_sitter_comment_external_scanner_create(void) { return NULL; }

void tree_sitter_comment_external_scanner_destroy(void *payload) {}

unsigned tree_sitter_comment_external_scanner_serialize(void *payload, char *buffer) { return 0; }

void tree_sitter_comment_external_scanner_deserialize(void *payload, const char *buffer,
                                                      unsigned length) {}

bool tree_sitter_comment_external_scanner_scan(void *payload, TSLexer *lexer,
                                               const bool *valid_symbols) {
  // All symbols are valid during error recovery; don't scan anything then.
  if (valid_symbols[INVALID_TOKEN]) {
    return false;
  }

  if (valid_symbols[NAME] && is_upper(lexer->lookahead)) {
    return scan_name(lexer);
  }

  return false;
}
