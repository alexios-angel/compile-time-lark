// A calculator. Its grammar calls itself on the left, which is the natural way
// to write this and what many parsers can't read. So 10 - 4 - 3 is 3.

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
NUMBER: /[0-9]+/
%ignore /[ \t]/
)x";
constexpr ctlark::lark<grammar> parser;

constexpr double evaluate(ctlark::node at) {
  if (at.is_token()) {
    double number = 0;
    for (const char digit : at.value()) {
      number = number * 10 + (digit - '0');
    }
    return number;
  }
  const auto [left, right] = at.children<2>();
  const double a = evaluate(left);
  const double b = evaluate(right);
  return at.data() == "add"   ? a + b
         : at.data() == "sub" ? a - b
         : at.data() == "mul" ? a * b
                              : a / b;
}

// The compiler does the sums.
static_assert(evaluate(parser.parse<"1 + 2 * 3">()) == 7);
static_assert(evaluate(parser.parse<"(1 + 2) * 3">()) == 9);
static_assert(evaluate(parser.parse<"10 - 4 - 3">()) == 3);

int main() {
  constexpr auto tree = parser.parse<"1 + 2 * (3 - 4) / 5">();
  std::cout << "1 + 2 * (3 - 4) / 5\n\n" << tree.pretty() << "\n= ";
  std::cout << evaluate(tree) << '\n';
}
