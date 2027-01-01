// A calculator. Its grammar calls itself on the left, which is the natural way
// to write this and what many parsers can't read. So 10 - 4 - 3 is 3.
//
//   $ ./calc "1 + 2 * (3 - 4) / 5" "-(0.5 + 1)"
//   0.6
//   -1.5

#include <ctparsing.hpp>
#include <iostream>

static constexpr ctll::fixed_string grammar = R"x(
?start: sum
?sum: sum "+" product -> add
    | sum "-" product -> sub
    | product
?product: product "*" atom -> mul
        | product "/" atom -> div
        | atom
?atom: NUMBER
     | "-" atom -> neg
     | "(" sum ")"
%import common.NUMBER
%ignore " "
)x";
constexpr ctparsing::lark<grammar> parser;

// What becomes of each part of a sum, from the numbers up to the whole.
// clang-format off
constexpr auto calculate = ctparsing::transformer<double>(
    "add", [](double a, double b) { return a + b; },
    "sub", [](double a, double b) { return a - b; },
    "mul", [](double a, double b) { return a * b; },
    "div", [](double a, double b) { return a / b; },
    "neg", [](double a) { return -a; },
    "NUMBER", ctparsing::to<double>);
// clang-format on

// The compiler does these sums.
static_assert(calculate.transform(parser.parse("1 + 2 * 3")) == 7);
static_assert(calculate.transform(parser.parse("(1 + 2) * 3")) == 9);
static_assert(calculate.transform(parser.parse("10 - 4 - 3")) == 3);

// The program does those of whoever runs it.
int main(int count, char **sums) {
  if (count < 2) {
    std::cout << parser.parse("1 + 2 * 3").pretty();
  }
  for (int i = 1; i < count; ++i) {
    try {
      std::cout << calculate.transform(parser.parse(sums[i])) << '\n';
    } catch (const ctparsing::unexpected_input &error) {
      std::cerr << error.what() << '\n';
    }
  }
}
