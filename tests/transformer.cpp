// Transformers, which make something else of a tree.
#include "check.hpp"

#include <ctlark.hpp>

#include <gmock/gmock.h>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

using ctlark::to;
using ctlark::transformer;
using std::string_view;

constexpr ctll::fixed_string grammar = R"x(
?start: sum
?sum: sum "+" product -> add
    | sum "-" product -> sub
    | product
?product: product "*" atom -> mul
        | atom
?atom: NUMBER
     | "-" atom -> neg
     | NAME
     | NAME "(" [sum ("," sum)*] ")" -> call
     | "(" sum ")"
NUMBER: /[0-9]+(\.[0-9]+)?/
NAME: /[a-z]+/
%ignore /\s+/
)x";
constexpr ctlark::lark<grammar> parser;

constexpr auto calculate = transformer<double>(
    "add", [](double a, double b) { return a + b; }, //
    "sub", [](double a, double b) { return a - b; }, //
    "mul", [](auto a, auto b) { return a * b; },     //
    "neg", [](auto a) { return -a; },                //
    "NAME", [](string_view name) { return name == "pi" ? 3.0 : 0.0; }, "NUMBER",
    to<double>);

CHECK(calculate.transform(parser.parse("1 + 2 * 3")) == 7);
CHECK(calculate.transform(parser.parse("10 - 4 - 3")) == 3);
CHECK(calculate.transform(parser.parse("-(1 + 2) * 0.5")) == -1.5);
CHECK(calculate.transform(parser.parse("7")) == 7); // the root is a token
CHECK(calculate.transform(parser.parse("2 * pi")) == 6);
constexpr auto sum = parser.parse("1 + 2 * 3");
CHECK(calculate.transform(sum.children()[1]) == 6); // a part of a tree

// the children as they are, and as their text
constexpr auto describe = transformer<int>(
    "add",
    [](ctlark::node left, string_view right) {
      return static_cast<int>(left.column() * 100 + right.size());
    },
    "mul",
    [](string_view left, int right) { // only the right one has a value
      return static_cast<int>(left.size()) * 1000 + right;
    },
    "NUMBER", to<int>, "NAME",
    [](ctlark::node name) { return static_cast<int>(name.column()); });
CHECK(describe.transform(parser.parse("   1 + 234")) == 403);
CHECK(describe.transform(parser.parse("234 * 5")) == 3005);
CHECK(describe.transform(parser.parse("  x")) == 3);

// any number of children
struct add_all {
  constexpr int operator()(ctlark::values<int> all) const {
    int total = 0;
    for (const int one : all) {
      total += one;
    }
    return all.empty() ? -1 : total * 10 + static_cast<int>(all.size());
  }
};
constexpr ctll::fixed_string list = "start: (NUMBER \",\"?)*\n"
                                    "NUMBER: /[0-9]/";
constexpr ctlark::lark<list> lists;
constexpr auto total = transformer<int>("start", add_all{}, "NUMBER", to<int>);
CHECK(total.transform(lists.parse("1,2,3")) == 63);
CHECK(total.transform(lists.parse("")) == -1);
CHECK(total.transform(lists.parse("5")) == 51);
CHECK(total.transform(lists.parse("123456789123456789")) == 918);

// up to eight as arguments of their own
constexpr auto count = transformer<int>(
    "start", [](auto... all) { return static_cast<int>(sizeof...(all)); });
CHECK(count.transform(lists.parse("")) == 0);
CHECK(count.transform(lists.parse("1")) == 1);
CHECK(count.transform(lists.parse("12345678")) == 8);

// one function for two and three
struct two_or_three {
  constexpr int operator()(int a, int b) const { return a * 10 + b; }
  constexpr int operator()(int a, int b, int c) const {
    return (*this)(a, b) * 10 + c;
  }
};
constexpr auto some = transformer<int>("start", two_or_three{}, //
                                       "NUMBER", to<int>);
CHECK(some.transform(lists.parse("12")) == 12);
CHECK(some.transform(lists.parse("123")) == 123);

// the first function with a name is the one that counts, as all others have to
// have another name
CHECK(transformer<int>(
          "NAME", [](string_view) { return 1; }, //
          "NAME", [](string_view) { return 2; })
          .transform(parser.parse("x")) == 1);

// nobody asks for the value of what has none
constexpr auto names =
    transformer<int>("call", [](string_view name, ctlark::node) {
      return static_cast<int>(name.size());
    });
CHECK(names.transform(parser.parse("max(1 + 2)")) == 3);

template <typename Function> std::string error_of(Function function) {
  try {
    (void)function();
  } catch (const ctlark::lark_error &error) {
    return error.what();
  }
  return "";
}

TEST(Transformer, SaysWhichFunctionIsNotThere) {
  EXPECT_EQ(error_of([] { return names.transform(parser.parse("x")); }),
            "ctlark: the transformer has no function for 'NAME'");
  EXPECT_EQ(
      error_of([] { return calculate.transform(parser.parse("1+f(2)")); }),
      "ctlark: the transformer has no function for 'call'");
  EXPECT_EQ(error_of([] { return transformer<int>().transform(sum); }),
            "ctlark: the transformer has no function for 'add'");
  EXPECT_EQ(
      error_of([] {
        return transformer<int>("start", add_all{}).transform(lists.parse("1"));
      }),
      "ctlark: the transformer has no function for 'NUMBER'");
}

TEST(Transformer, SaysWhichFunctionTakesOtherChildren) {
  EXPECT_EQ(error_of([] { return some.transform(lists.parse("1")); }),
            "ctlark: the function for 'start' doesn't take as many children as "
            "there are");
  EXPECT_EQ(error_of([] { return count.transform(lists.parse("123456789")); }),
            "ctlark: the function for 'start' doesn't take as many children as "
            "there are");
}

TEST(Transformer, LetsErrorsOfFunctionsThrough) {
  const auto read = transformer<int>("NUMBER", to<int>);
  EXPECT_EQ(error_of([&read] { return read.transform(parser.parse("1.5")); }),
            "ctlark: '1.5' is not a number");
}

/// What a compiler or a program for a calculator would make of a text.
struct expression {
  std::string name;
  std::unique_ptr<expression> left;
  std::unique_ptr<expression> right;
};
using pointer = std::unique_ptr<expression>;
pointer make(std::string name, pointer left = {}, pointer right = {}) {
  return std::make_unique<expression>(
      expression{std::move(name), std::move(left), std::move(right)});
}

TEST(Transformer, MovesItsValues) {
  const auto build = transformer<pointer>(
      "add",
      [](pointer a, pointer b) {
        return make("+", std::move(a), std::move(b));
      },
      "mul",
      [](pointer a, pointer b) {
        return make("*", std::move(a), std::move(b));
      },
      "NUMBER", [](string_view text) { return make(std::string(text)); });
  for (int i = 0; i < 2; ++i) { // it can do that as often as one likes
    const pointer made = build.transform(parser.parse("1 + 2 * 3"));
    EXPECT_EQ(made->name, "+");
    EXPECT_EQ(made->left->name, "1");
    EXPECT_EQ(made->right->name, "*");
    EXPECT_EQ(made->right->left->name, "2");
    EXPECT_EQ(made->right->right->name, "3");
  }
}

TEST(Transformer, MakesTexts) {
  const auto write = transformer<std::string>(
      "add", [](const std::string &a, std::string b) { return b + a + "+"; },
      "call",
      [](ctlark::values<std::string> all) {
        std::string text = std::move(all[0]) + "[";
        for (auto at = ++all.begin(); at != all.end(); ++at) {
          text += *at + (at->size() > 1 ? ";;" : ";");
        }
        return text + "]";
      },
      "NAME", to<std::string>, "NUMBER", to<std::string>);
  EXPECT_EQ(write.transform(parser.parse("1 + f(2, 33, x + 4)")),
            "f[2;33;;4x+;;]1+");
}

TEST(Transformer, GoesAsDeepAsATree) {
  std::string text = "1";
  for (int i = 0; i < 20000; ++i) {
    text += " + 1";
  }
  EXPECT_EQ(calculate.transform(parser.parse(text)), 20001);
  const std::string minus(20001, '-');
  EXPECT_EQ(calculate.transform(parser.parse(minus + "5")), -5);
}

TEST(Transformer, TakesAsManyChildrenAsATreeHas) {
  EXPECT_EQ(total.transform(lists.parse(std::string(20000, '1'))), 220000);
}

} // namespace
