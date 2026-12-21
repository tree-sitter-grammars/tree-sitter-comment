# tree-sitter-comment

[![CI](https://github.com/stsewd/tree-sitter-comment/actions/workflows/ci.yaml/badge.svg)](https://github.com/stsewd/tree-sitter-comment/actions/workflows/ci.yaml)

[Tree-sitter](https://github.com/tree-sitter/tree-sitter) grammar for comment tags like `TODO:`, `FIXME(user):`, etc.
Useful to be embedded inside comments.

## Syntax

Since comment tags aren't a programming language or have a standard,
I have chosen to follow popular conventions for the syntax.

### Comment tags

* Comment tags can contain:
  - Upper case ascii letters
  - Numbers (can't start with one)
  - `-`, `_` (they can't start or end with these characters)
* Optionally can have an user linked to the tag inside parentheses `()`
* The name must be followed by `:` and a whitespace

### Names

* Words that follow the same rules as the name of a tag, but aren't part of one,
  like `TODO` or `FIXME`, are recognized as names if they have at least two characters
* Upper case words joined by `-` are a single name, like `NOTE-BUG` or `TODO-123`
* A name can be followed by `-` and other text, like `BUG` in `BUG-Fix`

### URIs

* http and https links are recognized

### Issue references

* References like `#10` are recognized

Names and issue references must be separated from other text by whitespace or punctuation
like `.`, `,`, `:`, `(` or `-`; URIs only need to start a word.
Other text isn't part of the tree.

If you think there are other popular conventions this syntax doesn't cover,
feel free to open a issue.

## Examples

```
TODO: something needs to be done
TODO(stsewd): something needs to be done by @stsewd

XXX: fix something else.
XXX:    extra white spaces.

(NOTE: this works too).

NOTE-BUG (stsewd): tags can be separated by `-`
NOTE_BUG: or by `_`.

This will be recognized as a URI
https://github.com/stsewd/

FIXME this name and #10 are recognized too.
```

This is parsed as:

```scm
(source
  (tag
    (name))
  (tag
    (name)
    (user))
  (tag
    (name))
  (tag
    (name))
  (tag
    (name))
  (tag
    (name)
    (user))
  (tag
    (name))
  (name)
  (uri)
  (name)
  (issue))
```

## FAQ

### Can I match a tag that doesn't end in `:`, like `TODO`?

Words like `TODO` are `name` nodes, so this query matches them with or without `:`:

```scm
((name) @todo
 (#eq? @todo "TODO"))
```

To match only tags, use `(tag (name) @todo)`; to match only words without `:`, use `(source (name) @todo)`.

### Can I match a keyword in a hyphenated name, like `TODO-123`?

`TODO-123` is a single `name` node, so `#eq? @todo "TODO"` doesn't match it,
but you can match the whole name by its prefix:

```scm
((name) @todo
 (#match? @todo "^TODO(-|$)"))
```

### I'm using Neovim and don't see all tags highlighted

To avoid false positives, Neovim doesn't highlight all tags,
but a list of specific ones,
see the list at [`queries/comment/highlights.scm`](https://github.com/nvim-treesitter/nvim-treesitter/blob/master/queries/comment/highlights.scm).

If you want your tag highlighted, you can extend the query locally, see `:h treesitter-query`.
Or if you think it's very common, you can suggest it [upstream](https://github.com/nvim-treesitter/nvim-treesitter).

## Why C?

Tree-sitter is a [LR parser](https://en.wikipedia.org/wiki/LR_parser) for context-free grammars,
that means it works great for grammars that don't require backtracking,
or to keep a state for whitespaces (like indentation).
For these reasons, parsing _languages_ that need to keep a state or falling back to a general token,
it requires some manual parsing in C.

## Projects using this grammar

- [nvim-treesitter](https://github.com/nvim-treesitter/nvim-treesitter)
- [helix](https://github.com/helix-editor/helix)
- [zed-comment](https://github.com/thedadams/zed-comment)
- [zed-todo-tree](https://github.com/alexandretrotel/zed-todo-tree)
- Yours?

## Other grammars

- [tree-sitter-rst](https://github.com/stsewd/tree-sitter-rst): reStructuredText grammar.
