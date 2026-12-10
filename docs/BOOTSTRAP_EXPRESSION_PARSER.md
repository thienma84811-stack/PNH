# Bootstrap expression parser

`bootstrap/expression_parser.pnh` is an experimental recursive-descent parser written in PNH. It is a learning prototype and is not called by the production frontend.

The prototype presents a prompt repeatedly. Enter an expression to print its AST; enter a blank line or `exit` to leave. It must be run through the existing PNH interpreter, so this loop does not make the parser self-hosted.

## Supported subset

The scanner accepts ASCII identifiers, unsigned integer text, parentheses, commas, brackets, dots, arithmetic operators `+ - * /`, comparisons `== != < > <= >=`, and the words `not`, `and`, and `or`. Whitespace is limited to spaces and tabs. A leading minus is parsed as unary negation. Strings and array literals are unsupported.

The parser builds nested PNH lists. Its precedence, from lowest to highest, is:

1. `or`
2. `and`
3. `not`
4. Comparisons
5. `+` and `-`
6. `*` and `/`
7. Unary `-`
8. Calls, indexing, and member access

Calls accept comma-separated expressions, indexing accepts an expression, and member access accepts an identifier-like token. The prototype does not validate types, resolve names, evaluate the AST, or guarantee parity with the production grammar.

## Examples of AST shapes

These are structural examples of the intended nested-list representation, not results from a verified run:

- `1 + 2 * 3` → `['+', ['atom', '1'], ['*', ['atom', '2'], ['atom', '3']]]`
- `not a < b and ready` → `['and', ['not', ['<', ['atom', 'a'], ['atom', 'b']]], ['atom', 'ready']]`
- `obj.method(items[i], 2)` → `['call', ['member', ['atom', 'obj'], 'method'], [['index', ['atom', 'items'], ['atom', 'i']], ['atom', '2']]]`

## Current limitations

- No strings, decimal numbers, array literals, assignments, statements, or full PNH syntax.
- ASCII-only names; no Unicode identifiers or source locations.
- Limited malformed-input recovery; error nodes are not a production diagnostic system.
- The parser uses the current PNH interpreter and its built-ins. It is not a standalone compiler component.
- This revision has not been executed or checked against a parser conformance corpus.
