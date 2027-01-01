<h1 align="center">
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset=".github/banner.png">
    <img src=".github/banner.gif" width="100%" alt="ctparsing: write a grammar, and your C++ compiler grows the parser">
  </picture>
</h1>

**Write a grammar, and your C++ compiler turns it into a parser.**

[![CI](https://github.com/alexios-angel/compile-time-parsing/actions/workflows/ci.yml/badge.svg)](https://github.com/alexios-angel/compile-time-parsing/actions/workflows/ci.yml)
[![C++17 and later](https://img.shields.io/badge/C%2B%2B-17%20and%20later-blue)](#compilers)
[![Header only](https://img.shields.io/badge/header-only-blue)](#start-in-a-minute)
[![License](https://img.shields.io/badge/license-Apache--2.0%20with%20LLVM%20exception-blue)](LICENSE)

```c++
#include "ctparsing.hpp"
#include <iostream>
#include <string>

// The grammar says what a sum looks like ...
constexpr ctparsing::lark<R"x(
  ?start: sum
  ?sum: product | sum "+" product -> add | sum "-" product -> sub
  ?product: number | product "*" number -> mul | product "/" number -> div
  ?number: NUMBER | "(" sum ")"
  %import common.NUMBER
  %ignore " "
)x"> parser;

// ... and this is what each part of it means.
constexpr auto calculate = ctparsing::transformer<double>(
    "add", [](double a, double b) { return a + b; },
    "sub", [](double a, double b) { return a - b; },
    "mul", [](double a, double b) { return a * b; },
    "div", [](double a, double b) { return a / b; },
    "NUMBER", ctparsing::to<double>);

static_assert(calculate.transform(parser.parse("1 + 2 * 3")) == 7); // the compiler can do it

int main() {
  std::string text = "(1 + 2) * 3 - 4 / 8"; // and so can your program, with what somebody types
  std::cout << calculate.transform(parser.parse(text)) << "\n\n";
  std::cout << parser.parse("1 + 2 * 3").pretty();
}
```

```text
8.5

add
  1
  mul
    2
    3
```

That is a whole calculator. There is no tool to run before the build, no generated file to keep, and nothing to set up
when the program starts. The compiler has read the grammar, checked it, and made the tables of the parser.

## Why you may like it

- **A mistake in the grammar doesn't compile.** You see it, and your users never do:

  ```text
  ctparsing: reference to an undefined rule 'prodcut'
  ```

- **A mistake in the text is explained.** Nobody has to write these messages:

  ```text
  ctparsing: lexical error at line 1, column 20: no expected terminal matches
    width = 80, height 25
                       ^
  expected: '='
  ```

- **You write the grammar as you think it.** A rule may begin with itself, as `sum` does above, and no grammar is
  refused because of a "shift/reduce conflict". ctparsing reads every context-free grammar.
- **It is right.** The language of grammars and the trees are those of [lark](https://github.com/lark-parser/lark), the
  parsing library for Python. Its own answers are the tests: more than 6,000 for regexes, and about 300 texts for 77
  grammars.
- **It works while compiling, too.** A table, a config or a little language inside your code is checked by the build,
  and only the finished tree is left in the program.
- **It is fast.** With a grammar for JSON, a program reads 600 MB of messages [in a second](#speed-and-cost), and 20 GB if
  most of the text is inside of long strings. That is with the whole tree, on one core.
- **It is one header.** No dependencies, and it works with GCC, clang, Xcode and Visual Studio.

For gigabytes of numbers in JSON, take a library that can only read JSON.

**Contents:** [Start](#start-in-a-minute) | [Grammars](#grammars-in-a-minute) | [Examples](#learn-it-by-example) |
[Trouble](#when-something-is-wrong) | [Reference](#reference) | [From Python's lark](#coming-from-pythons-lark) |
[Speed](#speed-and-cost) | [Install](#install) | [For experts](#for-experts) | [Contributing](#contributing)

## Start in a minute

1. Put `ctparsing.hpp` beside your code. That is the whole library. Take it from the
   [newest release](https://github.com/alexios-angel/compile-time-parsing/releases/latest).

2. Save this as `hello.cpp`:

```c++
#include "ctparsing.hpp"
#include <iostream>

// The grammar stands between R"( and )". It says: a greeting, a comma, a name, an exclamation mark.
constexpr ctparsing::lark<R"(
  start: greeting "," NAME "!"
  greeting: "Hello" | "Good" ("morning" | "night")
  NAME: /[A-Z][a-z]*/
  %ignore " "
)"> parser;

int main() {
  auto tree = parser.parse("Good morning, Vietnam!");
  std::cout << "Somebody greets " << tree.children()[1] << "\n"; // Somebody greets Vietnam
}
```

3. Build and run it:

   ```sh
   c++ -std=c++20 hello.cpp -o hello && ./hello    # GCC, clang, Xcode
   cl /std:c++20 /EHsc hello.cpp && hello          # Visual Studio
   ```

The `20` matters: without it, many compilers say that a string can't be used there. You can't have C++20?
[C++17 works, too](#c17). You use CMake? See [Install](#install).

## Grammars in a minute

A grammar has two kinds of lines. A **rule**, in small letters, says which parts follow each other. A **terminal**, in
capitals, is a piece of text that isn't taken apart any further, such as a word or a number.

| You write | It means |
|---|---|
| `pair: NAME "=" NUMBER` | a rule: a name, then an equals sign, then a number |
| `NAME: /[a-z]+/` | a terminal. Between `/` and `/` stands a regex |
| `"if"` | exactly this text. With `"if"i`, `IF` and `If` are fine, too |
| `"a".."z"` | one character from a to z |
| `cat \| dog` | one or the other |
| `x?` | x, or nothing |
| `x*`, `x+` | any number of x, and at least one |
| `x~3`, `x~2..4` | three of them, and two to four |
| `( ... )` | a group, as in `item ("," item)*` |
| `[x]` | x, or a `None` in its place, so that the parts behind it keep their places |
| `%ignore " "` | spaces can stand between all parts |
| `%import common.NUMBER` | takes a terminal that is there already: `INT`, `SIGNED_NUMBER`, `ESCAPED_STRING`, `CNAME`, `WS` and [more](include/ctparsing/common.hpp) |
| `// ...` | a comment |

And these say what the tree looks like:

| You write | In the tree |
|---|---|
| `sum "+" product -> add` | this alternative is called `add` |
| `?sum: ...` | a `sum` with only one child makes way for the child |
| `_list: ...` | the children of `_list` go to the rule that asks for it |
| `_COMMA: ","` | the terminal is left out. So are texts in quotes, such as `"+"` |
| `!sum: ...` | nothing is left out |

A parser starts with the rule `start`, unless you name another one: `ctparsing::lark<grammar, "sum">`.

## Learn it by example

### Walk through a tree

```c++
#include "ctparsing.hpp"
#include <iostream>
#include <string>

constexpr ctparsing::lark<R"(
  start: setting ("," setting)*
  setting: NAME "=" NUMBER
  NAME: /[a-z]+/
  %import common.NUMBER
  %ignore " "
)"> parser;

int main() {
  std::string text = "width = 80, height = 25";
  for (auto setting : parser.parse(text).children()) {
    const auto [name, value] = setting.children<2>();
    std::cout << name << " is " << ctparsing::to<int>(value.value()) << "\n";
  }
}
```

```text
width is 80
height is 25
```

### Tell people what is wrong

`parse` throws if a text is wrong, and the message is made for the person who wrote that text:

```c++
#include "ctparsing.hpp"
#include <iostream>
#include <string>

constexpr ctparsing::lark<R"(
  start: setting ("," setting)*
  setting: NAME "=" NUMBER
  NAME: /[a-z]+/
  %import common.NUMBER
  %ignore " "
)"> parser;

int main() {
  std::string text = "width = 80, height 25";
  try {
    parser.parse(text);
  } catch (const ctparsing::unexpected_input &error) {
    std::cout << error.what() << "\n"; // or make your own from error.line(), error.column() and error.expected()
  }
}
```

```text
ctparsing: lexical error at line 1, column 20: no expected terminal matches
  width = 80, height 25
                     ^
expected: '='
```

You don't like exceptions? `parser.try_parse(text)` gives a tree or an error.

### Turn a text into another one

A transformer goes from the leaves of a tree up to its root, and a function for each name says what becomes of it:

```c++
#include "ctparsing.hpp"
#include <iostream>
#include <string>

constexpr ctparsing::lark<R"(
  start: part*
  ?part: WORDS | "*" part "*" -> bold | "_" part "_" -> italic
  WORDS: /[^*_]+/
)"> parser;

constexpr auto to_html = ctparsing::transformer<std::string>(
    "start", [](ctparsing::values<std::string> parts) {
      std::string all;
      for (const std::string &part : parts) {
        all += part;
      }
      return all;
    },
    "bold", [](std::string part) { return "<b>" + part + "</b>"; },
    "italic", [](std::string part) { return "<i>" + part + "</i>"; },
    "WORDS", ctparsing::to<std::string>);

int main() {
  std::string text = "Parsing is *not* _that_ hard.";
  std::cout << to_html.transform(parser.parse(text)) << "\n"; // Parsing is <b>not</b> <i>that</i> hard.
}
```

### Let the build check a table

With the text between `<` and `>`, the compiler parses it, always. A mistake in this table stops the build, and the
program begins with the finished tree:

```c++
#include "ctparsing.hpp"
#include <iostream>

constexpr ctparsing::lark<R"(
  start: route+
  route: METHOD PATH "->" NAME
  METHOD: "GET" | "POST"
  PATH: /[\/a-z]+/
  NAME: /[a-z_]+/
  %import common.WS
  %ignore WS
)"> routes;

constexpr auto table = routes.parse<R"(
  GET  /cats     -> list_cats
  POST /cats/new -> add_cat
)">();
static_assert(table.children().size() == 2);

int main() {
  for (auto route : table.children()) {
    const auto [method, path, name] = route.children<3>();
    std::cout << method << " " << path << " calls " << name << "\n";
  }
}
```

```text
GET /cats calls list_cats
POST /cats/new calls add_cat
```

### JSON in twelve lines

```c++
#include "ctparsing.hpp"
#include <iostream>
#include <string>

constexpr ctparsing::lark<R"(
  ?value: object | array | string
        | SIGNED_NUMBER -> number
        | "true" -> true | "false" -> false | "null" -> null
  array: "[" (value ("," value)*)? "]"
  object: "{" (pair ("," pair)*)? "}"
  pair: string ":" value
  string: ESCAPED_STRING
  %import common.ESCAPED_STRING
  %import common.SIGNED_NUMBER
  %import common.WS
  %ignore WS
)", "value"> json;

int main() {
  std::string text = R"({"name": "Ada", "born": 1815, "wrote": ["Note G"]})";
  std::cout << json.parse(text).pretty();
}
```

```text
object
  pair
    string	"name"
    string	"Ada"
  pair
    string	"born"
    number	1815
  pair
    string	"wrote"
    array
      string	"Note G"
```

More programs are in [`examples/`](examples/): lark's first example, a calculator, and a config that is baked into the
program.

## When something is wrong

**The grammar doesn't compile.** The compiler says `this grammar can't be used`. Print the reason:

```c++
#include "ctparsing.hpp"
#include <iostream>

static constexpr ctll::fixed_string grammar = R"(
start: WORD+
WORD: /[a-z+/
)";

int main() { std::cout << ctparsing::grammar_error<grammar>() << "\n"; }
```

```text
ctparsing: the grammar text is not valid Lark at line 3, column 8: this is never closed
  WORD: /[a-z+/
         ^
```

**The compiler says that something takes too many steps.** Names for that are "constexpr evaluation hit maximum step
limit" (clang), "constexpr evaluation operation count exceeds limit" (GCC) and "expression did not evaluate to a
constant" (Visual Studio). Small grammars are fine with what compilers allow. For larger ones allow more:

```text
clang          -fconstexpr-steps=500000000
GCC            -fconstexpr-ops-limit=3000000000 -fconstexpr-loop-limit=10000000
Visual Studio  /constexpr:steps500000000
```

CMake does that for you if you link `ctparsing::ctparsing`.

**A text isn't read the way you think.** Print `parser.parse(text).pretty()` first. If that doesn't help, see
[what the parser does](#see-what-the-parser-does).

**A text stops with "overflow".** There are grammars that can read a text in very many ways, and they need memory for
all of them. A list is the usual reason: write `list: item ("," item)*` or `list: list "," item | item`, and not
`list: item "," list | item`.

## Reference

### The parser

```cpp
constexpr ctparsing::lark<grammar> parser;            // starts with the rule `start`
constexpr ctparsing::lark<grammar, "sum"> sums;       // starts with the rule `sum`
parser.parse(text, "sum")                             // this one time
```

There are several ways to hand over a text:

| | When | What it gives |
|------|-----------|-----------|
| `parser.parse("1 + 2")` | while compiling as well as running. A literal of at most 1,023 bytes, whose tree has no more than about two nodes for each byte | a tree that owns everything, in arrays. It can be a constant |
| `parser.parse(text)` | while running. A `std::string`, a `std::string_view` or a buffer of any length. From C++20 on also inside of a constant | a `ctparsing::parse_tree`, which owns everything, on the heap |
| `parser.parse(std::move(text))` | while running, with a `std::string` that you don't need any more | the same, and the tree takes your text over without a copy |
| `parser.parse(ctparsing::borrowed{text})` | while running, with a text that stays where it is for as long as you use the tree, such as a file in memory | the same, but the tree only looks at your text |
| `parser.parse<"1 + 2">()` | always while compiling | a `ctparsing::node`, which looks into that constant |

`parser.matches<"1 + 2">` is a `bool`: whether the text fits.

### Trees and tokens

All of them give a tree or a token, with the names that Python's lark gives to everything:

| | |
|------|-----------|
| what it is | `is_tree()`, `is_token()`, `is_none()` |
| a tree | `data()` is its name, `children()` are its parts |
| a token | `type()` is the name of its terminal, `value()` its text. It is equal to its text: `child == "+"` |
| its children | `children()[0]`, `children()[-1]`, `children().slice(1, 3)`, `for (auto child : tree.children())`, `const auto [left, right] = tree.children<2>()` |
| searches | `find_data("add")`, `find_token("NUMBER")`, `find_pred(function)`, `scan_values(function)`, `iter_subtrees()`, `iter_subtrees_topdown()` |
| its place | `line()`, `column()`, `end_line()`, `end_column()`, `start_pos()`, `end_pos()` |
| printed | `repr()`, `pretty()`. Both turn into a `std::string` and go to streams |

Lines and columns count from 1. `start_pos()` counts bytes, where lark counts characters. `iter_subtrees()` gives
children before their parents. Trees can be compared with `==`, and all of this works in a constant as well.

A part of a tree is a `ctparsing::node`. It looks into the tree, so it is cheap to copy, and good for as long as the tree
is there. What you take out of a temporary tree takes the tree along, so both of these are fine:

```cpp
for (auto child : parser.parse(line).children()) { ... }
auto last = parser.parse(line).children()[-1];
```

To keep a part without the rest, make a tree of it: `ctparsing::parse_tree first = tree.children()[0];`

An optional part `[x]` that isn't there leaves a `None`, and `if (child)` asks whether a child is there. Write `(x)?` in
the grammar for a part that leaves nothing behind.

### Transformers

`ctparsing::transformer<T>(name, function, ...)` makes a `T` of each node that has a function. A tree can be as deep as
it likes. What a function gets depends on what it asks for:

| A function that asks for | Gets |
|------|-----------|
| a `double`, or whatever else the transformer makes | the value that was made of the child |
| a `std::optional<double>` | the same, or nothing if the child is an optional part `[x]` that isn't there |
| a `ctparsing::node` | the child as it is, with its name and its place |
| a `std::string_view` | the text of a token |
| a `ctparsing::values<double>` as its only argument | the values of all children, however many there are |

The values are moved, so a transformer can make a `std::unique_ptr`, too. What has no function has no value, and that is
an error only if somebody asks for it.

`ctparsing::to<T>` reads a number, in a constant as well: a whole one into any type of integer, and others into the
`float` or the `double` that is nearest to the text. It throws a `ctparsing::lark_error` if the text is no number or
doesn't fit.

### Errors

```cpp
try {
  use(parser.parse(line));
} catch (const ctparsing::unexpected_characters &error) { // nothing that is expected matches there
  error.line(), error.column(), error.pos_in_stream(), error.expected(), error.get_context();
} catch (const ctparsing::unexpected_eof &error) {        // the text ends too early
}                                                         // both are an unexpected_input

if (const auto tree = parser.try_parse(line)) {
  use(*tree);
} else {
  std::cerr << tree.message() << '\n';                    // tree.error() has the same as numbers
}
```

In a constant there is nobody who could catch that, so the compiler stops. It names the function
`no_expected_terminal_matches_here` or `the_text_ends_too_early`, and clang shows the line and the column next to it:
`in call to 'stop_at_line_and_column<unsigned long>(1, 9, 1)'`.

### Trees that are types

`ctparsing::parse<grammar, "text">()` gives a tree whose whole shape is its type, for metaprogramming. Every part can
have a type of its own then, and `if constexpr` can ask for it.

| Type | Has |
|------|-----------|
| `ctparsing::tree<data, children...>` | `data()`, `child<I>()`, `child_count()`, `empty()`, `get<"name">()`, `contains<"name">()`, `count<"name">()`, `repr()`, `pretty()` |
| `ctparsing::token<type, value>` | `type()`, `value()`, `size()`, `repr()`, `==` with a `std::string_view` |
| `ctparsing::none` | an optional part that isn't there |

`ctparsing::for_each_child(tree, function)` visits the children, each with its own type. `ctparsing::is_valid<grammar,
"text">` says whether a text fits, `ctparsing::error_message<grammar, "text">()` and `ctparsing::error_info<grammar,
"text">()` say what is wrong with it, and `ctparsing::grammar_error<grammar>()` what is wrong with a grammar. If you
define `CTPARSING_VERBOSE_ERRORS`, the message of a failed `parse` stands in the compiler's own error.

### Grammars

All that stands in [Grammars in a minute](#grammars-in-a-minute), and:

- templates, which are rules with parameters: after `_list{item, comma}: item (comma item)*`, a rule can ask for
  `_list{NUMBER, ","}`
- priorities of terminals, as in `KEYWORD.2: "if" | "else"`
- `%import common (INT, WS)` and `%import common.INT -> NUMBER`
- escapes such as `\n` and `\u00e9` in quotes. Texts are in UTF-8
- regexes as Python's `re` takes them: sets, classes, anchors, lazy and possessive quantifiers, atomic groups, groups
  with a name, references, conditions, looks ahead and behind, comments, and the flags `i m s x u` and `(?a:...)`. `\w`,
  `\d`, `\s` and the flag `i` know the characters of Unicode that Python 3.14 knows

**What is missing:** `%declare`, `%override`, `%extend`, imports from anywhere but `common`, terminals that ask for
themselves or for rules, and in regexes `\N{...}` and repeats above a million. Each is an error that says so.

**What differs from lark:**

- If a text can be read in several ways, you get one tree, always the same: the alternative that the grammar names first
  wins, and then the one whose first parts are longest. lark can give all of them
- Of the terminals that can come next, the one with the highest priority wins, then the longest match, then a text in
  quotes, then the one that the grammar names first. lark's LALR parser takes the first that matches, in an order that
  it makes of their priorities and lengths. Its Earley parser tries them all
- Priorities of rules are read, but not used
- In lark, loops over the same thing are one loop. In `"a"* "b" A*`, the first one says that no `a` stays in the tree,
  and the second one has to do the same. In ctparsing, each loop does what it says
- lark joins the parts of a terminal as text, so its `/a|b/ "c"` is `a|bc`. ctparsing refuses that and asks for
  `/(?:a|b)/ "c"`
- A regex can ask for a group by its number, which lark's own numbering breaks

### C++17

Before C++20, and with GCC 9, a string can't stand between `<` and `>`. Give it a name first:

```c++
// C++17
#include "ctparsing.hpp"
#include <iostream>

static constexpr auto grammar = ctll::fixed_string{"start: WORD+\nWORD: /[a-z]+/\n%ignore \" \"\n"};
constexpr ctparsing::lark<grammar> parser;

int main() {
  std::cout << parser.parse("it works").children().size() << " words\n"; // 2 words
}
```

## Coming from Python's lark

| Python | C++ |
|---|---|
| `parser = Lark(grammar)` | `constexpr ctparsing::lark<grammar> parser;` |
| `tree = parser.parse(text)` | `auto tree = parser.parse(text);` |
| `tree.data`, `tree.children` | `tree.data()`, `tree.children()` |
| `tree.children[-1]` | `tree.children()[-1]` |
| `token.type`, `str(token)` | `token.type()`, `token.value()` |
| `left, right = tree.children` | `const auto [left, right] = tree.children<2>();` |
| `tree.find_data("add")` | `tree.find_data("add")` |
| `class Calc(Transformer):` with a method for each name | `ctparsing::transformer<double>("add", [](double a, double b) { ... }, ...)` |
| `NUMBER = float` | `"NUMBER", ctparsing::to<double>` |
| `except UnexpectedInput as e:` | `catch (const ctparsing::unexpected_input &e)` |
| `print(tree.pretty())` | `std::cout << tree.pretty();` |

Most grammars work as they are. Look at [what is missing and what differs](#grammars) for the rest.

## Speed and cost

How much text a program reads in a second, and makes a tree of, with a JSON grammar. This is one core of a server of GitHub
(Xeon 6973P), built with `-O2` and nothing else, with texts of 10 KB:

| Text | clang 18 | GCC 14 |
|---|---|---|
| long strings (4,000 characters each) | 21 GB/s | 21 GB/s |
| strings (400 characters each) | 9.1 GB/s | 9.0 GB/s |
| short strings (40 characters each) | 1.5 GB/s | 1.4 GB/s |
| messages, as servers send them | 670 MB/s | 610 MB/s |
| numbers | 380 MB/s | 360 MB/s |

- A tree keeps a copy of your text. One that only [looks at it](#the-parser) reads long strings with 25 GB/s.
- In texts of 100 KB, short strings and numbers take two to two and a half times as long, because the tree needs new
  memory. All the others stay within 15 percent.
- GitHub's Mac reads the long strings with 16 GB/s and its ARM server with 11 GB/s, both with a tree that only looks.
- These are the figures for a grammar that never needs more than one token to know how to go on, which is what most
  languages are made for. All others are read by [another parser](#how-it-works), with 20 to 100 MB/s. So is every text that
  is read in a constant, and one with a mistake.

What it costs to compile one file, and how much memory the compiler takes:

| File | clang 18 | GCC 14 |
|---|---|---|
| only `#include <ctparsing.hpp>` | 0.3 s, 114 MB | 0.2 s, 75 MB |
| [`examples/hello.cpp`](examples/hello.cpp) | 0.5 s, 127 MB | 0.4 s, 115 MB |
| [`examples/calc.cpp`](examples/calc.cpp) | 0.7 s, 140 MB | 1.0 s, 166 MB |
| [`examples/config.cpp`](examples/config.cpp) | 0.6 s, 131 MB | 0.5 s, 124 MB |

Long texts cost more while compiling: 8 KB of JSON take clang 20 about 2 seconds, and Visual Studio 3.5 seconds and
1.3 GB.

## Install

| You use | Do this |
|---|---|
| nothing | take `ctparsing.hpp` from the [newest release](https://github.com/alexios-angel/compile-time-parsing/releases/latest) and put it beside your code |
| CMake | see below |
| CMake, installed | `cmake -B build && cmake --install build`, then `find_package(ctparsing 0.2 REQUIRED)` |
| Debian or Ubuntu | take the `.deb` from the newest release: `sudo apt install ./libctparsing-dev_*_all.deb` |
| Conan | `conan create .` in a clone of this repository |
| pkg-config | `pkg-config --cflags ctparsing`, after one of the installations above |
| modules | `-DCTPARSING_MODULE=ON`, then `import ctparsing;`. It needs C++23, CMake 3.30 and `import std` |

```cmake
include(FetchContent)
FetchContent_Declare(ctparsing
  GIT_REPOSITORY https://github.com/alexios-angel/compile-time-parsing
  GIT_TAG v0.2.0)
FetchContent_MakeAvailable(ctparsing)
target_link_libraries(your-program PRIVATE ctparsing::ctparsing)
```

### Compilers

GCC 9, clang 14, Xcode 16, Visual Studio 2019 16.11, and all that came after them. CI runs all tests as C++17 and as
C++20, except that GCC 9 only gets C++17, and Visual Studio only C++20.

## For experts

### How it works

1. **The grammar is read** by an ordinary parser ([`reader.hpp`](include/ctparsing/reader.hpp)) that happens to run in
   your compiler, and its regexes by [`regex_reader.hpp`](include/ctparsing/regex_reader.hpp).
2. **It becomes tables** ([`compile.hpp`](include/ctparsing/compile.hpp)). `*`, `+`, `?` and groups turn into plain
   productions, and each terminal into a small program for a [machine](include/ctparsing/machine.hpp) that matches as
   Python's `re` does.
3. **The text is read.** There are two parsers for that, and they give the same tree:
   - The fast one ([`shift_reduce.hpp`](include/ctparsing/shift_reduce.hpp)) only follows tables, one for the characters of
     a token and one for the rules, as the parsers of Bison do. [`automaton_maker.hpp`](include/ctparsing/automaton_maker.hpp)
     makes them, if one token is always enough to know how to go on. For a small grammar your compiler does that. For a large
     one the program does it once, when it reads its first text, which takes it less than a blink. Rules and groups that are
     the same share their states, and if all tokens can begin with the same row, they do. Long rows of letters are gone over
     [16 or 32 bytes at a time](include/ctparsing/blocks.hpp).
   - The other one is an Earley parser ([`earley.hpp`](include/ctparsing/earley.hpp)), which can read every context-free
     grammar. It reads in constants, for all grammars that the fast one can't read, and whatever the fast one refuses,
     because it knows what was expected where.

   Both only look for terminals that can come next ([`lexer.hpp`](include/ctparsing/lexer.hpp)). So a word can be a keyword
   in one place and a name in another.
4. **The tree is built** ([`tree_builder.hpp`](include/ctparsing/tree_builder.hpp)) as lark shapes it.

Only the memory is a template. All the rest is plain code, which the compiler reads once for all grammars. The same code
runs in a constant and in your program.

### What your compiler can count on

The work grows with the length of a grammar and of a text, never with a power of it, except for grammars that can read a
text in very many ways. These stop with an error when the memory for a text is used up, at most 64 times of what is
usual for its length, and don't take all of the computer's.

### See what the parser does

```cpp
// each step of the lexer and the parser, as a constant or while running
auto t = ctparsing::debug::traced_parse<grammar, "Hello, W0rld?">();   // t.ok, t.error, t.log.view()

// the tokens, and where the lexer stopped
auto tokens = ctparsing::debug::dump_tokens<grammar, "Hello, W0rld?">();
//   WORD 'Hello' @0..5
//   COMMA ',' @5..6
//   WORD 'W0rld' @7..12
//   ! lexical error at offset 12

// what became of the grammar: its terminals and its productions
constexpr auto tables = ctparsing::debug::dump_grammar<grammar>();
```

No debugger can step through a constant. But the same call in `main()` runs in your program: put a breakpoint into
`ctparsing::detail::run_pipeline`, and step through the text that fails while compiling.

## Contributing

`./check` does what CI does with one compiler. It needs [uv](https://docs.astral.sh/uv/), CMake, Ninja and clang.
[AGENTS.md](AGENTS.md) says where things are and what matters, for people and for machines. A wrong tree is the worst
fault that ctparsing can have: if you find one, please open an issue with the grammar and the text.

## Credits and license

The language of grammars and the shape of the trees are those of [lark](https://github.com/lark-parser/lark) by Erez
Shinan and its contributors. ctparsing began with the compile-time parser of
[CTRE](https://github.com/hanickadot/compile-time-regular-expressions) by Hana Dusíková, and still takes its strings from
there. Its regexes learned from [notre](https://github.com/alexios-angel/notre).

These are built on it: [compile-time-json](https://github.com/alexios-angel/compile-time-json),
[-json5](https://github.com/alexios-angel/compile-time-json5), [-xml](https://github.com/alexios-angel/compile-time-xml),
[-yaml](https://github.com/alexios-angel/compile-time-yaml) and
[-python](https://github.com/alexios-angel/compile-time-python).

Apache License 2.0 with LLVM Exceptions, see [LICENSE](LICENSE) and [NOTICE](NOTICE).
