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

# ctlark — compile-time Lark

A parsing **toolkit** at compile time: where the siblings each bake in
one grammar, ctlark takes *your* grammar — written in
[lark](https://github.com/lark-parser/lark)'s grammar language, as a
plain string — builds a parser out of it, and runs that parser over
your input, all while your code compiles. The result is a *type*,
shaped exactly like lark's trees:

```c++
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = R"(
start: WORD "," WORD "!"
WORD: /\w+/
%ignore " "
)";

constexpr auto tree = ctlark::parse<grammar, "Hello, World!">();

static_assert(tree.repr() ==
    "Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])");
static_assert(tree.child<0>().value() == "Hello");
static_assert(!ctlark::is_valid<grammar, "Hello World!">);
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

constexpr auto e = ctlark::lark<calc>::parse<"10 - 4 - 3">();
static_assert(e.data() == "sub");                 // (10 - 4) - 3: left associative
static_assert(e.child<0>().data() == "sub");
```

`examples/calc.cpp` folds that tree into a `double` with a recursive
`if constexpr` visitor — arithmetic proven by `static_assert`.

## How it works

Four layers, each feeding the next, all during compilation:

1. **Your grammar text is parsed** by CTLL (the compile-time LL(1)
   parser from CTRE), driven by a parse table
   ([`lark.hpp`](include/ctlark/lark.hpp)) that
   [Tablewright](https://github.com/alexios-angel/Tablewright)
   generates from [`lark.gram`](include/ctlark/lark.gram) — a grammar
   *of the Lark grammar language*, the compile-time analogue of lark's
   own `lark.lark`. Semantic actions build a type-level AST of your
   grammar.

2. **The AST is lowered to `constexpr` tables**
   ([`compile.hpp`](include/ctlark/compile.hpp)):
   - quantifiers, groups and alternations desugar into synthetic spliced rules (a plain CFG)
   - string literals become keyword terminals (merged with a terminal defined as the same literal, so `"let"` and `LET: "let"` are one token)
   - every terminal pattern compiles to a Thompson NFA over bytes

3. **The input is lexed and parsed as values**
   ([`earley.hpp`](include/ctlark/earley.hpp)): all terminal NFAs run
   together with longest-match-wins, `%ignore`d terminals are dropped,
   and an Earley parser with the Aycock-Horspool nullable fix
   recognizes the token stream — every CFG, left recursion included.
   One derivation is extracted deterministically and shaped by lark's
   rules.

4. **The flat result is lifted into types**
   ([`tree.hpp`](include/ctlark/tree.hpp),
   [`lift.hpp`](include/ctlark/lift.hpp)): `tree<...>`/`token<...>`
   with every accessor `constexpr`.

## The supported Lark subset

Grammar syntax:

* `rule: ...` and `TERMINAL: ...` definitions, alternatives with `|`
  (continuation lines starting with `|` included), comments with `//`

* atoms: `"string"` (with escapes and the `"..."i` case-insensitive
  flag), `"a".."z"` ranges, `/regex/` literals, rule and terminal
  references

* quantifiers `* + ?`, repetition `x ~ 3` and `x ~ 3..5`, groups
  `( ... )`, maybes `[ ... ]`

* `-> alias` on rule alternatives; terminal priorities `TERM.2:`

* tree-shaping modifiers: `?rule` (inline when a single child),
  `_rule` (always inline), `!rule` (keep all tokens), `_TERMINAL`
  (filtered from trees)

* `%ignore <pattern>`, `%import common.NAME [-> ALIAS]` and
  `%import common (A, B)` for a large subset of lark's `common.lark`
  (INT, SIGNED_NUMBER, ESCAPED_STRING, CNAME, WS, comments, ...) —
  reimplemented in [`common.hpp`](include/ctlark/common.hpp)

* regex subset: character classes `[a-z_]`/`[^...]`, escapes
  `\w \d \s \W \D \S \n \t \r \f \xNN` and escaped punctuation, `.`,
  alternation, `(?:...)` groups, `{n}`/`{n,}`/`{n,m}`, flags `i` and
  `s` (others accepted and ignored)

Tree shaping matches lark: anonymous and keyword tokens are filtered
from trees (kept under `!`), `?`/`_` inline, aliases rename (an alias
beats `?` inlining), and token values are the matched input spans.

**Not supported, by design** (grammar-text parse errors or diagnosed
grammar errors): `%declare`, `%override`, `%extend`, rule templates
`name{...}`, imports outside `common.*`, recursive terminals, rule
references inside terminals, and in regexes: anchors, lookarounds,
lazy quantifiers and backreferences.

**Documented divergences from lark:**

- ambiguous grammars yield one deterministic derivation (first-listed alternative, longest-first splits) instead of a forest
- `[x]` is plain `x?` (no `maybe_placeholders`)
- rule priorities are parsed but not used

## API

```c++
// parse to a tree type; any failure is a static_assert naming the
// failing stage and the diagnostic query to run
template <grammar, input, start = "start"> constexpr auto ctlark::parse();

// validity as bools (never a compile error for bad input)
template <grammar, input, start = "start"> constexpr bool ctlark::is_valid;
template <grammar> constexpr bool ctlark::grammar_valid;
template <grammar> constexpr std::string_view ctlark::grammar_error(); // static diagnostic

// what failed and where (see "Debugging" below)
template <grammar, input, start = "start"> constexpr error_info_t ctlark::error_info();
template <grammar, input, start = "start"> constexpr std::string_view ctlark::error_message();
template <grammar> constexpr error_info_t ctlark::grammar_error_info();

// the Python-flavoured spelling
template <grammar> struct ctlark::lark {
    static constexpr bool valid;
    static constexpr std::string_view error();
    template <input, start = "start"> static constexpr auto parse();
    template <input, start = "start"> static constexpr bool matches;
};
```

The nodes:

| Type | Accessors |
|------|-----------|
| `tree<data, children...>` | `data()`, `child<I>()`, `child_count()`, `empty()`, `get<"name">()` (first child tree with that data; missing is a compile error), `contains<"name">()`, `count<"name">()`, `repr()`, `pretty()` |
| `token<type, value>` | `type()` (the terminal name), `value()`, `size()`, `repr()`, `==` with `std::string_view` |

Both carry `static constexpr ctlark::kind node_kind` (`kind::tree`,
`kind::token`) and `is_tree()`/`is_token()` for `if constexpr`
dispatch, and `ctlark::for_each_child(node, f)` visits children each
with their own type. `repr()` and `pretty()` return
`std::string_view`s into static storage, formatted like lark's:

```
Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])
```

## Debugging

A failed `parse<>()` is a `static_assert` naming the failing stage
(lexical error, syntax error, bad grammar, pool overflow, depth
limit). The details are one query away, all computed at compile time:

```c++
constexpr auto info = ctlark::error_info<grammar, "[1, 2,]", "value">();
// info.kind      error_kind::lex / parse / bad_grammar / ... (none = success)
// info.position  byte offset of the failure
// info.line, info.column   1-based
// info.expected[0..expected_count)   the terminals some Earley item wanted

static_assert(ctlark::is_valid<grammar, input>, "see below");
constexpr auto why = ctlark::error_message<grammar, "[1, 2,]", "value">();
//   ctlark: lexical error at line 1, column 7: no expected terminal matches
//     [1, 2,]
//           ^
//   expected: ESCAPED_STRING, SIGNED_NUMBER, 'true', 'false', 'null', '[', '{'
```

`error_message()` renders into static storage, so it can be
`static_assert`ed against, printed at runtime, or surfaced in your own
diagnostics. For grammar-text syntax errors,
`grammar_error_info<grammar>()` gives the line and column *in the
grammar text* where the Lark parse stopped, and `grammar_error()`
messages name the offending symbol
(`ctlark: reference to an undefined rule 'missing'`).

**Verbose compiler errors.** Define `CTLARK_VERBOSE_ERRORS` and a
failed `parse<>()` also instantiates a marker template whose arguments
appear in the compiler's backtrace — the message, kind, line and
column are readable directly in the error output, no query needed:

```
In instantiation of 'struct ctlark::detail::parse_failed<
    diag_text{"ctlark: lexical error at line 1, column 7: no expected terminal matches"},
    ctlark::error_kind::lex, 1, 7>'
```

### Debugging constexpr evaluation

You cannot step a debugger through constant evaluation — but every
constexpr function here also runs at runtime, and the toolbox in
`ctlark::debug` is built around that:

```c++
// the parse, narrated: a recording trace of lexer and Earley events
constexpr auto t = ctlark::debug::traced_parse<grammar, "Hello, W0rld?">();
static_assert(t.log.view().find("lex: no terminal matches") != std::string_view::npos);
// t.ok, t.error (an error_info_t), t.log.view() / t.log.events

// the SAME call in main() executes the parser at runtime: set a
// breakpoint in ctlark::detail::run_pipeline and step through the
// exact input that fails at compile time
auto rt = ctlark::debug::traced_parse<grammar, "Hello, W0rld?">();

// runtime input against the compile-time tables: iterate on inputs
// without recompiling (recognition + token stream, heap-allocated)
auto r = ctlark::debug::parse_runtime<grammar>("Hello, World!");
// r.ok, r.error, r.tokens ({name, value, offset})

// what did the contextual lexer produce, and where did it stop?
constexpr auto toks = ctlark::debug::dump_tokens<grammar, "Hello, W0rld?">();
//   WORD 'Hello' @0..5
//   COMMA ',' @5..6
//   WORD 'W0rld' @7..12
//   ! lexical error at offset 12

// what does the Earley parser actually run? (lowered terminals,
// %ignore flags, desugared productions)
constexpr auto tables = ctlark::debug::dump_grammar<grammar>();
```

Compile with `-DCTLARK_DEBUG_STDERR` to also stream trace events to
stderr as they happen when a traced parse runs at runtime.

**Internal invariants.** Define `CTLARK_DEBUG` to arm
`CTLARK_CONSTEXPR_ASSERT` checks inside the parser. A violated check
stops constant evaluation with an error pointing at the assert line
and its message (the classic call-to-non-constexpr-function trick);
at runtime it aborts. Undefined, the checks compile away entirely —
as does the tracer when no trace log is passed, so none of this costs
constexpr budget in normal builds.

**Overflow vs the compiler's budget.** Two different things can stop
a big parse: the library's own pools
(`error_kind::overflow`/`depth` — queryable, raise the input size or
simplify the grammar) and the compiler's constexpr-step ceiling (a
hard compiler error naming `-fconstexpr-steps` or
`-fconstexpr-ops-limit` — not catchable; raise the flags below).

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
with `-DCTLARK_CONSTEXPR_LIMITS=OFF`), and the Makefiles set them.
The whole test battery — a dozen grammars including JSON and the
calculator — compiles in seconds.

## C++17

With a pre-C++20 compiler, inputs and keys are `constexpr
ctll::fixed_string` variables with linkage instead of string literals:

```c++
static constexpr auto grammar = ctll::fixed_string{"start: /[a-z]+/\n"};
static constexpr auto input = ctll::fixed_string{"hello"};
constexpr auto tree = ctlark::parse<grammar, input>();
```

## Building and integrating

Header-only. Pick whichever fits your project:

**CMake, as a subdirectory or via FetchContent:**

```cmake
add_subdirectory(compile-time-lark)   # or FetchContent_MakeAvailable(ctlark)
target_link_libraries(your-target PRIVATE ctlark::ctlark)
```

**CMake, installed** (`cmake -B build && cmake --install build`):

```cmake
find_package(ctlark 0.1 REQUIRED)
target_link_libraries(your-target PRIVATE ctlark::ctlark)
```

The install also ships a `pkg-config` file (`ctlark.pc`). Tests and
examples build only when ctlark is the top-level project
(`CTLARK_BUILD_TESTS`, `CTLARK_BUILD_EXAMPLES`); `CTLARK_CXX_STANDARD`
selects the advertised standard (default 20). CPack can produce
TGZ/ZIP archives (plus DEB/RPM where the tooling exists), and
`-DCTLARK_MODULE=ON` builds `ctlark.cppm` as a named C++ module
(experimental; needs CMake 3.30+, a modules-capable toolchain and
`import std`).

**No build system:** add `include/` to your include path (plus the
constexpr flags above), or copy the amalgamated
[`single-header/ctlark.hpp`](single-header/ctlark.hpp) (regenerate
with `make single-header`, which needs the
[quom](https://pypi.org/project/quom/) tool).

Requires C++17 (C++20 for the string-literal API). Runnable demos live
in [`examples/`](examples/).

Run the tests (compilation is the test — the suite is `static_assert`s):

```bash
make CXX=clang++                       # C++20
make CXX=clang++ CXX_STANDARD=17
# or through CMake/CTest:
cmake -B build && cmake --build build && ctest --test-dir build
```

After editing [`lark.gram`](include/ctlark/lark.gram), regenerate the
parse table with `make regrammar` (needs Tablewright).

## License

Apache License 2.0 with LLVM Exceptions (see [LICENSE](LICENSE)).
The CTLL parser is Hana Dusíková's work, via notre; the grammar
language is lark's; see [NOTICE](NOTICE).
