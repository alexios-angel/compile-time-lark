# ctlark examples

Each example is a single self-contained program; the interesting work
happens at compile time and `main()` prints what the compiler already
proved.

| Example | Shows |
|---------|-------|
| [`hello.cpp`](hello.cpp) | lark's first example: `Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])`, `repr()`, `pretty()`, rejection as `static_assert` |
| [`calc.cpp`](calc.cpp) | a **left-recursive** expression grammar (Earley handles what LL/PEG cannot), `->` aliases and `?` inlining, and a recursive `if constexpr` visitor evaluating the typed tree at compile time |
| [`config.cpp`](config.cpp) | an invented configuration language: custom keywords, nesting, `%import common.*`, `%ignore` comments, and compile-time queries over the document |

Build and run them all:

```bash
make run          # or: make CXX=clang++ run
```

Every example compiles with the raised constexpr limits the Makefile
sets (see the top-level README).
