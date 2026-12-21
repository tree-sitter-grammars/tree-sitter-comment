/**
 * @file Grammar for code tags like TODO:, FIXME(user): for the tree-sitter parsing library
 * @author Santos Gallegos <stsewd@proton.me>
 * @license MIT
 */

/// <reference types="tree-sitter-cli/dsl" />
// @ts-check

// The external scanner (src/scanner.c) lexes everything except the parts of a tag after its
// name. Plain text is lexed into large hidden chunks, so the tree only has nodes for tags, bare
// names, URIs and issue references.
export default grammar({
  name: "comment",

  externals: ($) => [
    $._tag_name,
    $._bare_name,
    $.uri,
    $.issue,
    $._text,
    $._error_sentinel,
  ],

  rules: {
    source: ($) =>
      repeat(
        choice(
          $.tag,
          alias($._bare_name, $.name),
          $.uri,
          $.issue,
          $._text,
        ),
      ),

    tag: ($) =>
      seq(
        alias($._tag_name, $.name),
        optional(seq("(", alias(/[^()]+/, $.user), ")")),
        ":",
      ),
  },
});
