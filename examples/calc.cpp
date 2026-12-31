// A calculator whose grammar AND result live at compile time. The
// grammar is left-recursive - the natural way to write expression
// grammars, and exactly what LL/PEG parsers cannot do; the Earley
// parser underneath handles it, so precedence and associativity fall
// out of the grammar shape. A recursive if-constexpr visitor folds the
// typed tree into a double before the program exists.
//
// Build: make calc

#include <ctlark.hpp>
#include <iostream>

static constexpr ctll::fixed_string grammar = R"x(
?start: expr
?expr: expr "+" term   -> add
     | expr "-" term   -> sub
     | term
?term: term "*" atom   -> mul
     | term "/" atom   -> div
     | atom
?atom: NUMBER
     | "(" expr ")"
NUMBER: /[0-9]+(\.[0-9]+)?/
%ignore /[ \t]/
)x";

using calc = ctlark::lark<grammar>;
static_assert(calc::valid);

template <typename Node> constexpr double eval(Node) {
  if constexpr (Node::node_kind == ctlark::kind::token) {
    double value = 0;
    double scale = 1;
    bool fraction = false;
    for (const char c : Node::value()) {
      if (c == '.') {
        fraction = true;
      } else if (fraction) {
        scale /= 10;
        value += (c - '0') * scale;
      } else {
        value = value * 10 + (c - '0');
      }
    }
    return value;
  } else {
    constexpr auto op = Node::data();
    const double lhs = eval(Node::template child<0>());
    const double rhs = eval(Node::template child<1>());
    if constexpr (op == std::string_view{"add"}) {
      return lhs + rhs;
    } else if constexpr (op == std::string_view{"sub"}) {
      return lhs - rhs;
    } else if constexpr (op == std::string_view{"mul"}) {
      return lhs * rhs;
    } else {
      return lhs / rhs;
    }
  }
}

template <ctll::fixed_string expression>
constexpr double result = eval(calc::parse<expression>());

// arithmetic, proven during compilation
static_assert(result<"1 + 2 * 3"> == 7.0);
static_assert(result<"(1 + 2) * 3"> == 9.0);
static_assert(result<"10 - 4 - 3"> == 3.0); // left associative
static_assert(result<"1 + 2 * (3 - 4) / 5"> == 0.6);
static_assert(result<"2.5 * 4"> == 10.0);

int main() {
  constexpr auto tree = calc::parse<"1 + 2 * (3 - 4) / 5">();
  std::cout << "1 + 2 * (3 - 4) / 5\n\n"
            << tree.pretty() << "\n= " << result<"1 + 2 * (3 - 4) / 5"> << "\n";
}
