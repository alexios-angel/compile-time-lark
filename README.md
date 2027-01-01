> **Attribution:** built on the CTLL compile-time LL(1) parser from
> [CTRE](https://github.com/hanickadot/compile-time-regular-expressions)
> by Hana Dusíková (via the [notre](https://github.com/alexios-angel/notre)
> fork); the grammar language and tree model are
> [lark](https://github.com/lark-parser/lark)'s, by Erez Shinan and the
> lark-parser project. Sibling projects:
> [compile-time-json](https://github.com/alexios-angel/compile-time-json),
> [compile-time-json5](https://github.com/alexios-angel/compile-time-json5),
> [compile-time-xml](https://github.com/alexios-angel/compile-time-xml).
> Apache License 2.0 with LLVM Exceptions; see [NOTICE](NOTICE).

# ctparsing — compile-time Lark

A parsing **toolkit** at compile time: where the siblings each bake in
one grammar, ctparsing takes *your* grammar — written in
[lark](https://github.com/lark-parser/lark)'s grammar language, as a
plain string — builds a parser out of it, and runs that parser over
your input, all while your code compiles. The result is a *type*,
shaped exactly like lark's trees:

```c++
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = R"(
start: WORD "," WORD "!"
WORD: /\w+/
%ignore " "
)";

constexpr auto tree = ctparsing::parse<grammar, "Hello, World!">();

static_assert(tree.repr() ==
    "Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])");
static_assert(tree.child<0>().value() == "Hello");
static_assert(!ctparsing::is_valid<grammar, "Hello World!">);
```

Because the input side is a real **Earley parser** (running in
`constexpr`, not in templates), the *full class of context-free
grammars* works — including left recursion, the natural way to write
expression grammars and the thing LL and PEG parsers famously reject:

```c++
static constexpr ctll::fixed_string calc = R"x(
?start: expr
?expr: expr "+" term -> add
     | expr "-" term -> sub
     | term
?term: term "*" atom -> mul
     | atom
?atom: NUMBER
     | "(" expr ")"
NUMBER: /[0-9]+(\.[0-9]+)?/
%ignore /[ \t]/
)x";

constexpr ctparsing::lark<calc> parser;
constexpr auto e = parser.parse("10 - 4 - 3");
static_assert(e.data() == "sub");                 // (10 - 4) - 3: left associative
static_assert(e.children()[0].data() == "sub");
```

The same call reads what comes while the program runs:

```c++
for (std::string line; std::getline(std::cin, line);) {
  try {
    std::cout << parser.parse(line).pretty();
  } catch (const ctparsing::unexpected_input &error) {
    std::cerr << error.what() << '\n'; // the line, a mark below the place, and what could come there
  }
}
```

And a transformer makes something else of a tree, with a function for each
name:

```c++
constexpr auto calculate = ctparsing::transformer<double>(
    "add", [](double a, double b) { return a + b; },
    "sub", [](double a, double b) { return a - b; },
    "mul", [](double a, double b) { return a * b; },
    "NUMBER", ctparsing::to<double>);

static_assert(calculate.transform(parser.parse("1 + 2 * 3")) == 7); // while compiling
std::cout << calculate.transform(parser.parse(line)) << '\n';       // while running
```

## How it works

Four layers, each feeding the next, all during compilation:

1. **Your grammar text is read**
   ([`reader.hpp`](include/ctparsing/reader.hpp)) by an ordinary
   recursive-descent parser that happens to run while you compile.

2. **The grammar is lowered to `constexpr` tables**
   ([`compile.hpp`](include/ctparsing/compile.hpp)):
   - quantifiers, groups and alternations desugar into synthetic spliced rules (a plain CFG)
   - literals and regexes in rules become terminals. One that is defined with a name already, such as `LET: "let"`, is used for `"let"`, too. The others get the names that lark gives them: `LET`, `COMMA` for `","`, `__ANON_0`
   - every terminal becomes a small program for a machine that matches just like Python's `re` ([`machine.hpp`](include/ctparsing/machine.hpp))

3. **The input is lexed and parsed as values**
   ([`earley.hpp`](include/ctparsing/earley.hpp)): of the terminals that
   can come next, the one with the highest priority wins, then the
   longest match. `%ignore`d terminals are dropped, and an Earley parser with the Aycock-Horspool nullable fix
   recognizes the token stream — every CFG, left recursion included.
   One derivation is extracted deterministically and shaped by lark's
   rules.

4. **The flat result is lifted into types**
   ([`tree.hpp`](include/ctparsing/tree.hpp),
   [`lift.hpp`](include/ctparsing/lift.hpp)): `tree<...>`/`token<...>`
   with every accessor `constexpr`.

## The supported Lark subset

Grammar syntax:

* `rule: ...` and `TERMINAL: ...` definitions, alternatives with `|`
  (continuation lines starting with `|` included), comments with `//`

* atoms: `"string"` (with escapes and the `"..."i` case-insensitive
  flag), `"a".."z"` ranges, `/regex/` literals, rule and terminal
  references

* quantifiers `* + ?`, repetition `x ~ 3` and `x ~ 3..5`, groups
  `( ... )`

* optional parts `[ ... ]`, which leave a `None` for each child that isn't
  there, so that the others keep their places

* templates, which are rules with parameters: after
  `_list{item, comma}: item (comma item)*`, a rule can ask for
  `_list{NUMBER, ","}`

* `-> alias` on rule alternatives; terminal priorities `TERM.2:`

* tree-shaping modifiers: `?rule` (inline when a single child),
  `_rule` (always inline), `!rule` (keep all tokens), `_TERMINAL`
  (filtered from trees)

* `%ignore <pattern>`, `%import common.NAME [-> ALIAS]` and
  `%import common (A, B)` for every terminal of lark's `common.lark`
  (INT, SIGNED_NUMBER, ESCAPED_STRING, CNAME, WS, comments, ...) —
  reimplemented in [`common.hpp`](include/ctparsing/common.hpp)

* regexes as Python's `re` takes them: sets, classes, anchors, lazy and
  possessive quantifiers, atomic groups, groups with a name, references,
  conditions, looks ahead and behind, comments, and the flags `i m s x u`
  and `(?a:...)`. Texts are in UTF-8, and `\w`, `\d`, `\s` and the flag
  `i` know the characters of Unicode that Python 3.14 knows

Tree shaping matches lark: the tokens of literals in rules and of
terminals like `_THIS` are dropped from trees (kept under `!`), those of
regexes and of names stay, `?`/`_` inline, aliases rename (an alias
beats `?` inlining), and token values are the matched input spans.

**Not supported, by design** (grammar-text parse errors or diagnosed
grammar errors): `%declare`, `%override`, `%extend`, imports outside
`common.*`, recursive terminals, rule references inside terminals, and
in regexes: `\N{...}` and repeats above a million.

**Documented divergences from lark:**

- ambiguous grammars yield one deterministic derivation (first-listed alternative, longest-first splits) instead of a forest
- rule priorities are parsed but not used
- of the terminals that can come next, the one with the highest priority wins, then the longest match, then a literal, then the one that the grammar names first. lark's LALR parser takes the first that matches, in an order that it makes of their priorities and lengths. Its Earley parser tries them all
- lark joins the parts of a terminal as text, so its `/a|b/ "c"` is `a|bc`. ctparsing refuses that and asks for `/(?:a|b)/ "c"`
- a regex can ask for a group by its number, which lark's own numbering breaks in Python

## API

```c++
// parse to a tree type; any failure is a static_assert naming the
// failing stage and the diagnostic query to run
template <grammar, input, start = "start"> constexpr auto ctparsing::parse();

// validity as bools (never a compile error for bad input)
template <grammar, input, start = "start"> constexpr bool ctparsing::is_valid;
template <grammar> constexpr bool ctparsing::grammar_valid;
template <grammar> constexpr std::string_view ctparsing::grammar_error(); // static diagnostic

// what failed and where (see "Debugging" below)
template <grammar, input, start = "start"> constexpr error_info_t ctparsing::error_info();
template <grammar, input, start = "start"> constexpr std::string_view ctparsing::error_message();
template <grammar> constexpr error_info_t ctparsing::grammar_error_info();

// the parser as an object, as in Python. Its trees are values
template <grammar, start = "start"> class ctparsing::lark {
    static constexpr auto parse(text, std::string_view from = start);     // throws
    static constexpr auto try_parse(text, std::string_view from = start); // a tree or an error
    template <input, from = start> static constexpr node parse();         // a constant
    template <input, from = start> static constexpr bool matches;
    static constexpr bool valid;                                          // the grammar
    static constexpr std::string_view error();
};

// makes something else of a tree
template <Result> constexpr auto ctparsing::transformer(name, function, ...); // has transform(tree)
template <T> constexpr auto ctparsing::to;                                    // to<double>("1.5")
```

There are three ways to hand over a text:

| | when | what it gives |
|------|-----------|-----------|
| `parser.parse("1 + 2")` | While compiling as well as running. A literal of at most 1,023 bytes, whose tree has no more than about two nodes for each byte | A tree that owns everything, in arrays. It can be a constant |
| `parser.parse(text)` | While running. A `std::string`, a `std::string_view` or a buffer of any length. From C++20 on also inside of a constant | A `ctparsing::parse_tree`, which owns everything, on the heap |
| `parser.parse<"1 + 2">()` | Always while compiling | A `ctparsing::node`, which looks into that constant |

All three give a tree or a token, with the names that Python's lark gives to everything:

| | |
|------|-----------|
| what it is | `is_tree()`, `is_token()`, `is_none()` |
| a tree | `data()`, `children()` |
| a token | `type()`, `value()`, and it is equal to its text: `child == "+"` |
| its children | `children()[0]`, `children()[-1]`, `children().slice(1, 3)`, `for (auto child : tree.children())`, `const auto [left, right] = tree.children<2>()` |
| searches | `find_data("add")`, `find_token("NUMBER")`, `find_pred(function)`, `scan_values(function)`, `iter_subtrees()`, `iter_subtrees_topdown()` |
| its place | `line()`, `column()`, `end_line()`, `end_column()`, `start_pos()`, `end_pos()` |
| printed | `repr()`, `pretty()`. Both turn into a `std::string` and go to streams |

Lines and columns count from 1, as in lark. `start_pos()` counts bytes, where lark counts
characters. `iter_subtrees()` gives children before their parents, from the left to the right. Trees
can be compared with `==`, and all of this works in a constant as well as while a program runs.

A part of a tree is a `ctparsing::node`. It looks into the tree, so it is cheap to copy, and good for
as long as the tree is there. What you take out of a temporary tree takes the tree along, so both of
these are fine:

```c++
for (auto child : parser.parse(line).children()) { ... }
auto last = parser.parse(line).children()[-1];
```

To keep a part without the rest, make a tree of it: `ctparsing::parse_tree first = tree.children()[0];`

**An optional part** `[x]` that isn't there leaves a `None` in its place, as in Python. So what
comes after it is always at the same place, and `if (child)` asks whether a child is there:

```c++
// call: NAME "(" [arguments] ")" [NAME]
const auto [name, arguments, label] = call.children<3>();
if (arguments) { ... }
```

Write `(x)?` in the grammar for a part that leaves nothing behind.

**A transformer** goes from the leaves of a tree up to its root, like the `Transformer` of Python's
lark, and a tree can be as deep as it likes. The function for a tree gets its children as arguments,
and that for a terminal gets the token. What an argument is depends on its type:

| A function that asks for | gets |
|------|-----------|
| a `double`, or whatever else the transformer makes | the value that was made of the child |
| a `std::optional<double>` | the same, or nothing if the child is an optional part `[x]` that isn't there |
| a `ctparsing::node` | the child as it is, with its name and its place |
| a `std::string_view` | the text of a token |
| a `ctparsing::values<double>` as its only argument | the values of all children, however many there are |

The values are moved, so a transformer can make a `std::unique_ptr` or a `std::string`, too. What
has no function has no value, and that is an error only if somebody asks for it.

`ctparsing::to<T>` reads a number, in a constant as well as while a program runs: a whole one into any
type of integer, and others into the `float` or the `double` that is nearest to the text. It throws
a `ctparsing::lark_error` if the text is no number or doesn't fit.

**When a text is wrong**, `parse` throws what Python's lark raises, and `try_parse` gives the same
as a value:

```c++
try {
  use(parser.parse(line));
} catch (const ctparsing::unexpected_characters &error) { // nothing that is expected matches there
  error.line(), error.column(), error.pos_in_stream(), error.expected(), error.get_context();
} catch (const ctparsing::unexpected_eof &error) {        // the text ends too early
}                                                      // both are an unexpected_input

if (const auto tree = parser.try_parse(line)) {
  use(*tree);
} else {
  std::cerr << tree.message() << '\n'; // tree.error() has the same as numbers
}
```

In a constant there is nobody who could catch that, so the compiler stops. It names the function
`no_expected_terminal_matches_here` or `the_text_ends_too_early`, and clang shows the line and the
column next to it: `in call to 'stop_at_line_and_column<unsigned long>(1, 9, 1)'`.

The types that `ctparsing::parse` gives:

| Type | Accessors |
|------|-----------|
| `tree<data, children...>` | `data()`, `child<I>()`, `child_count()`, `empty()`, `get<"name">()` (first child tree with that data; missing is a compile error), `contains<"name">()`, `count<"name">()`, `repr()`, `pretty()` |
| `token<type, value>` | `type()` (the terminal name), `value()`, `size()`, `repr()`, `==` with `std::string_view` |

An optional part `[x]` that isn't there is a `ctparsing::none`. All three
carry `static constexpr ctparsing::kind node_kind` (`kind::tree`,
`kind::token`, `kind::none`) and `is_tree()`, `is_token()` and
`is_none()` for `if constexpr` dispatch, and
`ctparsing::for_each_child(node, f)` visits children each with their own
type. `repr()` and `pretty()` return `std::string_view`s into static
storage, formatted like lark's:

```
Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])
```

## Debugging

A failed `parse<>()` is a `static_assert` naming the failing stage
(lexical error, syntax error, bad grammar, pool overflow). The details
are one query away, all computed at compile time:

```c++
constexpr auto info = ctparsing::error_info<grammar, "[1, 2,]", "value">();
// info.kind      error_kind::lex / parse / bad_grammar / ... (none = success)
// info.position  byte offset of the failure
// info.line, info.column   1-based
// info.expected[0..expected_count)   the terminals some Earley item wanted

static_assert(ctparsing::is_valid<grammar, input>, "see below");
constexpr auto why = ctparsing::error_message<grammar, "[1, 2,]", "value">();
//   ctparsing: lexical error at line 1, column 7: no expected terminal matches
//     [1, 2,]
//           ^
//   expected: ESCAPED_STRING, SIGNED_NUMBER, 'true', 'false', 'null', '[', '{'
```

`error_message()` renders into static storage, so it can be
`static_assert`ed against, printed at runtime, or surfaced in your own
diagnostics. `grammar_error<grammar>()` does the same for a grammar. It
names the rule or terminal that is wrong
(`ctparsing: reference to an undefined rule 'missing'`), or shows the place
where the text can't be read:

```
ctparsing: the grammar text is not valid Lark at line 2, column 8: this is never closed
  word: /[a-z+/
         ^
```

`grammar_error_info<grammar>()` gives that place as numbers.

**Verbose compiler errors.** Define `CTPARSING_VERBOSE_ERRORS` and a
failed `parse<>()` also instantiates a marker template whose arguments
appear in the compiler's backtrace — the message, kind, line and
column are readable directly in the error output, no query needed:

```
In instantiation of 'struct ctparsing::detail::parse_failed<
    diag_text{"ctparsing: lexical error at line 1, column 7: no expected terminal matches"},
    ctparsing::error_kind::lex, 1, 7>'
```

### Debugging constexpr evaluation

You cannot step a debugger through constant evaluation — but every
constexpr function here also runs at runtime, and the toolbox in
`ctparsing::debug` is built around that:

```c++
// the parse, narrated: a recording trace of lexer and Earley events
constexpr auto t = ctparsing::debug::traced_parse<grammar, "Hello, W0rld?">();
static_assert(t.log.view().find("lex: no terminal matches") != std::string_view::npos);
// t.ok, t.error (an error_info_t), t.log.view() / t.log.events

// the SAME call in main() executes the parser at runtime: set a
// breakpoint in ctparsing::detail::run_pipeline and step through the
// exact input that fails at compile time
auto rt = ctparsing::debug::traced_parse<grammar, "Hello, W0rld?">();

// runtime input against the compile-time tables: iterate on inputs
// without recompiling (recognition + token stream, heap-allocated)
auto r = ctparsing::debug::parse_runtime<grammar>("Hello, World!");
// r.ok, r.error, r.tokens ({name, value, offset})

// what did the contextual lexer produce, and where did it stop?
constexpr auto toks = ctparsing::debug::dump_tokens<grammar, "Hello, W0rld?">();
//   WORD 'Hello' @0..5
//   COMMA ',' @5..6
//   WORD 'W0rld' @7..12
//   ! lexical error at offset 12

// what does the Earley parser actually run? (lowered terminals,
// %ignore flags, desugared productions)
constexpr auto tables = ctparsing::debug::dump_grammar<grammar>();
```

Compile with `-DCTPARSING_DEBUG_STDERR` to also stream trace events to
stderr as they happen when a traced parse runs at runtime.

**Too much for a compiler.** Two different things can stop a big parse. The
first is the compiler's own limit of steps, which it names:
`-fconstexpr-steps` or `-fconstexpr-ops-limit`. Raise it as shown below. The
second is ctparsing's memory. It begins with what is usual for the length of a
text, and takes four times as much until that is enough, but no more than 64
times while compiling (`error_kind::overflow`). A grammar that can read a text
in very many ways needs the square of its length, and so does a list whose
rule calls itself at its end: write `list: list "," item | item` or
`list: item ("," item)*`, and not `list: item "," list | item`.

## Constexpr limits

An Earley parse is a real algorithm running in the constant evaluator,
and compilers cap that budget conservatively. Trivial grammars fit the
defaults; anything real wants the limits raised:

```
clang:  -fconstexpr-steps=500000000 -fconstexpr-depth=1024
gcc:    -fconstexpr-ops-limit=3000000000 -fconstexpr-loop-limit=10000000 -fconstexpr-depth=1024
msvc:   /constexpr:steps500000000 /constexpr:depth1024
```

The CMake target carries these on its interface automatically (opt out
with `-DCTPARSING_CONSTEXPR_LIMITS=OFF`).
The whole test battery — a dozen grammars including JSON and the
calculator — compiles in seconds.

## C++17

With a pre-C++20 compiler, inputs and keys are `constexpr
ctll::fixed_string` variables with linkage instead of string literals:

```c++
static constexpr auto grammar = ctll::fixed_string{"start: /[a-z]+/\n"};
static constexpr auto input = ctll::fixed_string{"hello"};
constexpr auto tree = ctparsing::parse<grammar, input>();
```

## Building and integrating

Header-only. Pick whichever fits your project:

**CMake, as a subdirectory or via FetchContent:**

```cmake
add_subdirectory(compile-time-parsing)   # or FetchContent_MakeAvailable(ctparsing)
target_link_libraries(your-target PRIVATE ctparsing::ctparsing)
```

**CMake, installed** (`cmake -B build && cmake --install build`):

```cmake
find_package(ctparsing 0.1 REQUIRED)
target_link_libraries(your-target PRIVATE ctparsing::ctparsing)
```

The install also ships a `pkg-config` file (`ctparsing.pc`). Tests and
examples build only when ctparsing is the top-level project
(`CTPARSING_BUILD_TESTS`); `CTPARSING_CXX_STANDARD`
selects the advertised standard (default 20). CPack can produce
TGZ/ZIP archives (plus DEB/RPM where the tooling exists), and
`-DCTPARSING_MODULE=ON` builds `ctparsing.cppm` as a named C++ module
(experimental; needs CMake 3.30+, a modules-capable toolchain and
`import std`).

**No build system:** add `include/` to your include path (plus the
constexpr flags above), or copy the amalgamated
[`single-header/ctparsing.hpp`](single-header/ctparsing.hpp) (regenerate
with `tools/single_header.py`).

Requires C++17 (C++20 for the string-literal API). Runnable demos live
in [`examples/`](examples/).

Run the tests, of which most have to hold while they compile, too:

```bash
cmake --workflow --preset release
./check                                # all that CI checks with one compiler
```

## License

Apache License 2.0 with LLVM Exceptions (see [LICENSE](LICENSE)).
The CTLL parser is Hana Dusíková's work, via notre; the grammar
language is lark's; see [NOTICE](NOTICE).
