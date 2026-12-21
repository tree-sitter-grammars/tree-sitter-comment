// External scanner for comments.
//
// Lexes everything except the parts of a tag after its name:
//  - the name of a tag like `TODO:`, `TODO(user):` or `TODO (user):`;
//  - bare names: words of at least two characters like `TODO` or `NOTE-BUG`;
//  - http and https URIs;
//  - issue references like `#123`;
//  - all other text, in hidden chunks that end only before one of the tokens above.
//
// Names and issue references start and end at whitespace, the start or end of the input, or one of
// the separators below; URIs start at the beginning of a word. The scanner only stops a text chunk
// before a possible token, and never ends another token before a character that can start one, so
// every scan starts at a position where a token can start, or at a character that can't start one.

#include "tree_sitter/parser.h"

#include <stdbool.h>
#include <stdint.h>

enum TokenType {
  TAG_NAME,
  BARE_NAME,
  URI,
  ISSUE,
  TEXT,
  ERROR_SENTINEL,
};

static inline bool is_upper(int32_t c) { return c >= 'A' && c <= 'Z'; }

static inline bool is_lower(int32_t c) { return c >= 'a' && c <= 'z'; }

static inline bool is_digit(int32_t c) { return c >= '0' && c <= '9'; }

static inline bool is_newline(int32_t c) { return c == '\n' || c == '\r'; }

static inline bool is_space(int32_t c) {
  return c == ' ' || c == '\f' || c == '\t' || c == '\v' || is_newline(c);
}

static inline bool is_blank(int32_t c) { return is_space(c) && !is_newline(c); }

// Characters that make up words. All non-ASCII characters count, so that letters do.
static inline bool is_word(int32_t c) {
  return is_upper(c) || is_lower(c) || is_digit(c) || c == '_' || c >= 0x80;
}

// Characters allowed inside (but not at the start or end of) a name.
static inline bool is_internal_char(int32_t c) { return c == '-' || c == '_'; }

static inline bool is_name_char(int32_t c) {
  return is_upper(c) || is_digit(c) || is_internal_char(c);
}

// Characters that end a URI when followed by whitespace or another end character.
static inline bool is_end_char(int32_t c) {
  switch (c) {
    case '.':
    case ',':
    case ':':
    case ';':
    case '!':
    case '?':
    case '\\':
    case '\'':
    case '"':
    case '`':
    case '}':
    case ']':
    case ')':
    case '>':
      return true;
    default:
      return false;
  }
}

// Characters that separate names and issue references from other text.
static inline bool is_separator(int32_t c) {
  switch (c) {
    case '/':
    case '<':
    case '(':
    case '[':
    case '{':
    case '-':
      return true;
    default:
      return is_end_char(c);
  }
}

// Whether a name or issue reference can end before `c`, or start after it. `0` is the start or end
// of the input.
static inline bool is_token_end(int32_t c) { return c == 0 || is_space(c) || is_separator(c); }

// Whether a token can start with `c` when it follows `previous`. URIs only need to start a word.
static inline bool is_token_start(int32_t previous, int32_t c) {
  if (c == 'h') {
    return !is_word(previous);
  }
  return (is_upper(c) || c == '#') && is_token_end(previous);
}

typedef struct {
  TSLexer *lexer;
  // The last character consumed, or `0` at the start of the scan.
  int32_t previous;
  // Whether the scanner is looking ahead from inside a text chunk. The chunk ends before the
  // token, so the token's own end is not marked.
  bool peek;
} Scanner;

static inline void consume(Scanner *s) {
  s->previous = s->lexer->lookahead;
  s->lexer->advance(s->lexer, false);
}

static inline void mark_end(Scanner *s) {
  if (!s->peek) {
    s->lexer->mark_end(s->lexer);
  }
}

// Consumes `string` and returns whether all of it matched.
static bool consume_string(Scanner *s, const char *string) {
  for (; *string != '\0'; string++) {
    if (s->lexer->lookahead != *string) {
      return false;
    }
    consume(s);
  }
  return true;
}

// The scan_* functions return whether a token ends at the last mark. If not, the text continues
// from the current position, and no character that can start a token has been skipped.

// Scans the name of a tag or a bare name, starting at an uppercase letter.
static bool scan_name(Scanner *s) {
  TSLexer *lexer = s->lexer;
  unsigned length = 0;
  unsigned name_length = 0;

  // The name is the longest run of name characters that doesn't end with an internal character
  // and is followed by the end of a token, so `BUG` in `BUG-Fix` and `NOTE-BUG` in `NOTE-BUG-`.
  while (is_name_char(lexer->lookahead)) {
    consume(s);
    length++;
    if (!is_internal_char(s->previous) && is_token_end(lexer->lookahead)) {
      mark_end(s);
      name_length = length;
    }
  }

  // A tag is the whole run, an optional user `\s*(...)` that is non-empty and on one line, `:`
  // and whitespace.
  bool is_tag = !is_internal_char(s->previous);
  bool in_user = false;
  if (is_tag && (is_blank(lexer->lookahead) || lexer->lookahead == '(')) {
    while (is_blank(lexer->lookahead)) {
      consume(s);
    }
    is_tag = lexer->lookahead == '(';
    if (is_tag) {
      in_user = true;
      consume(s);
      bool has_user = false;
      while (lexer->lookahead != ')' && lexer->lookahead != '(' &&
             !is_newline(lexer->lookahead) && !lexer->eof(lexer)) {
        consume(s);
        has_user = true;
      }
      is_tag = lexer->lookahead == ')' && has_user;
      if (is_tag) {
        consume(s);
      }
    }
  }
  if (is_tag && lexer->lookahead == ':') {
    consume(s);
    if (is_space(lexer->lookahead) || lexer->eof(lexer)) {
      lexer->result_symbol = TAG_NAME;
      return true;
    }
  }

  if (name_length >= 2) {
    lexer->result_symbol = BARE_NAME;
    return true;
  }
  // The user can contain other tokens, so the text has to end at the name.
  lexer->result_symbol = TEXT;
  return in_user;
}

// Scans a URI, starting at `h`.
//
// A URI starts with http:// or https://, and contains at least one character after that. It ends
// before whitespace, or before an end character that is followed by whitespace or another end
// character.
static bool scan_uri(Scanner *s) {
  TSLexer *lexer = s->lexer;
  if (!consume_string(s, "http")) {
    return false;
  }
  if (lexer->lookahead == 's') {
    consume(s);
  }
  if (!consume_string(s, "://")) {
    return false;
  }

  bool found = false;
  while (!lexer->eof(lexer) && !is_space(lexer->lookahead)) {
    consume(s);
    // An end character belongs to the URI only if what follows it continues the URI.
    if (is_end_char(s->previous) &&
        (lexer->eof(lexer) || is_space(lexer->lookahead) || is_end_char(lexer->lookahead))) {
      break;
    }
    mark_end(s);
    found = true;
  }
  lexer->result_symbol = URI;
  return found;
}

// Scans an issue reference like `#123`, starting at `#`.
static bool scan_issue(Scanner *s) {
  TSLexer *lexer = s->lexer;
  consume(s);
  if (!is_digit(lexer->lookahead)) {
    return false;
  }
  while (is_digit(lexer->lookahead)) {
    consume(s);
  }
  if (!is_token_end(lexer->lookahead)) {
    return false;
  }
  mark_end(s);
  lexer->result_symbol = ISSUE;
  return true;
}

void *tree_sitter_comment_external_scanner_create(void) { return NULL; }

void tree_sitter_comment_external_scanner_destroy(void *payload) {}

unsigned tree_sitter_comment_external_scanner_serialize(void *payload, char *buffer) { return 0; }

void tree_sitter_comment_external_scanner_deserialize(void *payload, const char *buffer,
                                                      unsigned length) {}

bool tree_sitter_comment_external_scanner_scan(void *payload, TSLexer *lexer,
                                               const bool *valid_symbols) {
  // All symbols are valid during error recovery; don't scan anything then. Otherwise, either all
  // of them are valid or (inside a tag) none.
  if (valid_symbols[ERROR_SENTINEL] || !valid_symbols[TEXT]) {
    return false;
  }

  while (is_space(lexer->lookahead)) {
    lexer->advance(lexer, true);
  }
  if (lexer->eof(lexer)) {
    return false;
  }

  // The first pass scans a token at the start. After that, the scan is inside a text chunk, which
  // ends before the next token.
  Scanner s = {lexer, 0, false};
  while (!lexer->eof(lexer)) {
    int32_t c = lexer->lookahead;
    if (is_token_start(s.previous, c)) {
      if (s.peek) {
        lexer->mark_end(lexer);
      }
      if (is_upper(c) ? scan_name(&s) : c == 'h' ? scan_uri(&s) : scan_issue(&s)) {
        if (s.peek) {
          lexer->result_symbol = TEXT;
        }
        return true;
      }
    } else {
      consume(&s);
    }
    s.peek = true;
  }
  lexer->mark_end(lexer);
  lexer->result_symbol = TEXT;
  return true;
}
