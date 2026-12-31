// lark's first example, at compile time: the grammar is a string, the
// input is a string, and the tree exists before the program runs -
// main() only prints what the compiler already proved.
//
// Build: make hello

#include <ctlark.hpp>
#include <iostream>

static constexpr ctll::fixed_string grammar = R"(
start: WORD "," WORD "!"
WORD: /\w+/
%ignore " "
)";

constexpr auto tree = ctlark::parse<grammar, "Hello, World!">();

// the exact shape lark would print
static_assert(tree.repr() ==
              "Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])");
static_assert(tree.data() == "start");
static_assert(tree.child<0>().value() == "Hello");
static_assert(tree.child<1>().value() == "World");

// and what it must NOT accept - also settled at compile time
static_assert(!ctlark::is_valid<grammar, "Hello World!">);
static_assert(!ctlark::is_valid<grammar, "Hello, W0rld?">);

int main() { std::cout << tree.repr() << "\n\n" << tree.pretty(); }
