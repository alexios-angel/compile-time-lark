# ctparsing examples

Each example is a single self-contained program; the interesting work
happens at compile time and `main()` prints what the compiler already
proved.

| Example | Shows |
|---------|-------|
| [`hello.cpp`](hello.cpp) | lark's first example: `Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])`, `repr()`, `pretty()`, rejection as `static_assert` |
| [`calc.cpp`](calc.cpp) | a **left-recursive** expression grammar (Earley handles what LL/PEG cannot), `->` aliases and `?` inlining, and a transformer that does the sums: some while it compiles, and those of the command line |
| [`config.cpp`](config.cpp) | an invented configuration language: custom keywords, nesting, `%import common.*`, `%ignore` comments, and compile-time queries over the document |

## Building

The build with CMake makes a test of each, so `ctest` runs them. To build one
alone:

```bash
clang++ -std=c++20 -fconstexpr-steps=500000000 -I../include calc.cpp -o calc && ./calc
g++ -std=c++20 -I../include calc.cpp -o calc && ./calc
```
