# ctlark — compile-time Lark

Header-only C++ library: give it a **Lark grammar** as a string plus an input string, and it
builds an Earley parser and runs it over the input **entirely at compile time**. The result is a
`tree<>`/`token<>` *type* shaped like lark's trees. This repo is the **ctlark CORE**; the sibling
repos (compile-time-json/json5/yaml/xml, plus compile-time-python for `ctll`) consume it as a git
SUBMODULE at `external/compile-time-lark`.

## Build & test

Compiling the tests **is** the test — `tests/*.cpp` are `static_assert` suites; a clean build passes.

```bash
make CXX=clang++                     # C++20 (default); builds a PCH once, then every tests/*.cpp -> .o
make CXX=g++-14 CXX_STANDARD=17      # C++17 also supported (CI: gcc 12-14, clang 15-18, std 17 & 20)
make clean
# via CMake/CTest:
cmake -B build && cmake --build build -j && ctest --test-dir build
```

Flags are fixed in the Makefile: `-std=c++20 -Iinclude -O2 -pedantic -Wall -Wextra -Werror
-Wconversion`. Code must stay **warning-clean under `-Werror -Wconversion`**.

Constexpr Earley needs a **huge budget**; the Makefile sets it (gcc:
`-fconstexpr-ops-limit=3000000000 -fconstexpr-loop-limit=10000000 -fconstexpr-depth=1024`; clang:
`-fconstexpr-steps=500000000 -fconstexpr-depth=1024`). CMake attaches these on its interface
(opt out with `-DCTLARK_CONSTEXPR_LIMITS=OFF`).

## Layout

- `include/ctlark.hpp` — umbrella header; public API + doc comments live here. Read this first.
- `include/ctlark/` — core: `lark.gram` (grammar OF the Lark language) → generated `lark.hpp`;
  `compile.hpp` (AST → constexpr tables), `earley.hpp` (lex + Earley parse), `actions.hpp`/`ast.hpp`
  (CTLL semantic actions), `tree.hpp`/`lift.hpp` (result types), `diag.hpp` (`error_info`),
  `debug.hpp`, `assert.hpp`, `common.hpp` (lark `common.lark` subset).
- `include/ctll/` — **vendored** CTLL (compile-time LL(1) parser from CTRE). Do not treat as core.
- `tests/` (`document.cpp`, `cxx17.cpp`), `examples/` (`hello`, `calc`, `config`).
- `tools/sync-vendor.sh` — bumps the consumers' `external/compile-time-lark` submodules (see Gotchas).
- `single-header/ctlark.hpp` — generated amalgamation. `ctlark.cppm` — C++ module (`import std`).

## Public API (namespace `ctlark`)

- `parse<grammar, input, start="start">()` — parse to a tree/token type; any failure is a
  `static_assert` naming the failing stage.
- `is_valid<g,in,start>`, `grammar_valid<g>` — bools, never a compile error.
- `grammar_error<g>()` — static reason string. `error_info<g,in,start>()` /
  `grammar_error_info<g>()` — `error_info_t` (kind/position/line/column/expected).
- `error_message<g,in,start>()` — rendered caret diagnostic as a `std::string_view`.
- `lark<grammar>` wrapper: `::parse<in,start>()`, `::matches<in>`, `::valid`, `::error()`.
- `ctlark::debug`: `traced_parse`, `parse_runtime` (runs at runtime), `dump_tokens`, `dump_grammar`.
- Macros: `CTLARK_VERBOSE_ERRORS` (embed kind/line/col in the compiler backtrace),
  `CTLARK_DEBUG` + `CTLARK_CONSTEXPR_ASSERT` (internal invariants), `CTLARK_DEBUG_STDERR`.

## Conventions

- **C++17/20 CNTTP split:** `CTLL_CNTTP_COMPILER_CHECK` gates the `CTLARK_STRING_INPUT` macro —
  string-literal NTTP in C++20, `const auto&` to `constexpr ctll::fixed_string` vars in C++17.
  New template APIs must use `CTLARK_STRING_INPUT`, not raw `ctll::fixed_string`.
- Library overflow/depth (`error_kind::overflow`/`depth`, queryable) is **distinct** from hitting
  the compiler's own `-fconstexpr-steps`/`-ops-limit` cap (a hard, uncatchable compiler error).
- Prefer **ripgrep (`rg`)**. Work on **`main`** (github.com/alexios-angel/compile-time-lark).

## Gotchas

- **Consumers pull via SUBMODULE:** this repo is the source of truth for `include/ctlark` +
  `include/ctll`; the format repos and compile-time-python pin it as a git submodule at
  `external/compile-time-lark`. After editing the core: commit, **push**, then run
  `tools/sync-vendor.sh` (fast-forwards + stages each consumer's submodule gitlink); build each
  consumer (compiling IS the test), regenerate its `single-header/`, and commit the gitlink there.
  **Never edit the submodule checkout** inside a consumer.
- **Grammar is data:** editing `include/ctlark/lark.gram` requires regenerating `lark.hpp` with
  `make regrammar` (needs Tablewright + python3 + the `lark` package; run as
  `PYTHONPATH=<tablewright-repo> make regrammar TABLEWRIGHT="python3 -m tablewright"`). Do not
  hand-edit `lark.hpp`. Tablewright is the open replacement for CTRE's closed desatomat tool.
- **Zero-width lookahead:** terminal regexes support `(?=...)`/`(?!...)`. Terminals compile to a
  Thompson NFA (compile.hpp `emit_nfa`) simulated by the lexer (earley.hpp); a lookahead is an
  assertion edge (cedge.assert_kind) the epsilon-closure gates via `assertion_holds` (a nested
  sub-NFA run at the current offset). Adding an AST node here means: pk opcode + emit node
  (ast.hpp), an `is_expr<>` entry (actions.hpp — MISSING it silently breaks the fold), and every
  no-default `switch(pk)` (compile.hpp).
- **single-header:** `make single-header` (needs `quom`); prepends `LICENSE`. Generated — don't edit.
- **Attribution:** preserve `NOTICE`/`LICENSE` — CTLL is Hana Dusíková's (CTRE, via the notre fork);
  the Lark grammar language and tree model are lark's (Erez Shinan / lark-parser). Apache-2.0 w/ LLVM
  Exceptions.
