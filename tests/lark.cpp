// The parser as an object, with texts that come while compiling and while the
// program runs, and what becomes of the wrong ones.
#include "check.hpp"

#include <ctparsing.hpp>

#include <gmock/gmock.h>
#include <string>
#include <string_view>
#include <utility>

namespace {

using ctparsing::error_kind;
using ctparsing::parse_tree;
using std::string_view;

constexpr ctll::fixed_string grammar = R"x(
?start: sum
?sum: sum "+" product -> add
    | product
?product: product "*" atom -> mul
        | atom
?atom: NUMBER
     | "(" sum ")"
NUMBER: /[0-9]+/
%ignore /\s+/
)x";
constexpr ctparsing::lark<grammar> parser;

// the tree of a literal is a constant
constexpr auto tree = parser.parse("1 + 2 * 3");
CHECK(tree.data() == "add" && tree.children().size() == 2);
CHECK(tree.children()[0] == "1" && tree.children()[1].data() == "mul");
CHECK(tree.repr() ==
      "Tree('add', [Token('NUMBER', '1'), "
      "Tree('mul', [Token('NUMBER', '2'), Token('NUMBER', '3')])])");
CHECK(tree.children()[1].column() == 5);
constexpr ctparsing::node product = tree.children()[1];
CHECK(product == parser.parse("2*3") && parser.parse("2*3") == product);

// nothing has to be kept in a variable first
CHECK(parser.parse("1 + 2").data() == "add");
CHECK(parser.parse("1 + 2").children()[1] == "2");
CHECK(parser.parse("1 + 2").children()[1].value() == "2");
CHECK(parser.parse("1 + 2").children().back().value() == "2");
CHECK(parser.parse("1 + 2").children().slice(1).front() == "2");
CHECK(parser.parse("1 + 2").find_token("NUMBER").front() == "1");
CHECK(parser.parse("1 * 2 + 3").find_data("mul").front().children()[0] == "1");
CHECK(parser.parse("1 + 2").repr() ==
      "Tree('add', [Token('NUMBER', '1'), Token('NUMBER', '2')])");
CHECK(parser.parse("1 + 2").pretty() == "add\n  1\n  2\n");
CHECK(parser.parse("7").is_token() && parser.parse("7").type() == "NUMBER");

constexpr int add_up() {
  int sum = 0;
  for (const auto child : parser.parse("1 + 2").children()) {
    sum += child.value()[0] - '0';
  }
  for (const auto number : parser.parse("3 + 4 * 5").find_token("NUMBER")) {
    sum += number.value()[0] - '0';
  }
  return sum;
}
CHECK(add_up() == 15);

// another start rule
CHECK(parser.parse("(1 + 2)", "atom").data() == "add");
constexpr ctll::fixed_string atom = "atom";
CHECK(!ctparsing::lark<grammar, atom>::try_parse("1 + 2"));
CHECK(ctparsing::lark<grammar, atom>::parse("1 + 2", "sum").data() == "add");

// each loop says for itself whether its tokens stay, also where both read the
// same
constexpr ctll::fixed_string two_loops = "start: \"a\"* \"b\" A*\nA: \"a\"";
CHECK(ctparsing::lark<two_loops>::parse("aabaaa").children().size() == 3);

// asking whether a text is right
CHECK(parser.try_parse("1 + 2") && !parser.try_parse("1 + x"));
CHECK(parser.try_parse("1 + 2")->data() == "add");
CHECK((*parser.try_parse("1 + 2")).children()[0].value() == "1");
CHECK(parser.try_parse("1 + 2").error().ok());
CHECK(parser.try_parse("1 + 2").message() == "");

constexpr auto wrong = parser.try_parse("1 +\n 2 x 3");
CHECK(wrong.error().kind == error_kind::lex);
CHECK(wrong.error().position == 7 && wrong.error().line == 2);
CHECK(wrong.error().column == 4 && wrong.error().expected_count == 2);
CHECK(wrong.message() ==
      "ctparsing: lexical error at line 2, column 4: no expected terminal "
      "matches\n   2 x 3\n     ^\nexpected: '+', '*'");
CHECK(parser.try_parse("1 +").error().kind == error_kind::parse);
CHECK(parser.try_parse("1 +").error().column == 4);
CHECK(parser.try_parse("1", "no").error().kind == error_kind::no_start_rule);
CHECK(parser.try_parse("1", "no").message() ==
      "ctparsing: the start rule 'no' is not defined in the grammar");

constexpr ctll::fixed_string many =
    R"(start: "a"|"b"|"c"|"d"|"e"|"f"|"g"|"h"|"i"|"j"|"k"|"l"|"m"|"n")";
CHECK(ctparsing::lark<many>::try_parse("x").error().expected_count == 12);
CHECK(ctparsing::lark<many>::try_parse("x").error().expected_total == 14);

// a literal can have up to 1,023 bytes
#define A16 "aaaaaaaaaaaaaaaa"
#define A128 A16 A16 A16 A16 A16 A16 A16 A16
#define A512 A128 A128 A128 A128
#define A111 A16 A16 A16 A16 A16 A16 "aaaaaaaaaaaaaaa"
constexpr ctll::fixed_string letters = "start: /a+/";
CHECK(ctparsing::lark<letters>::parse(A16 A16 A16).end_column() == 49);
CHECK(ctparsing::lark<letters>::parse(A512 A128 A128 A128 A16 A111).end_pos() ==
      1023);

// and take more memory than is usual: each two of these can be one
constexpr ctll::fixed_string pairs = "start: start start | \"a\"";
CHECK(ctparsing::lark<pairs>::try_parse(A16 A16 A16 "aaaaaaaaaaaa"));

// In C++20 a constant can read a text of any kind, if it doesn't keep the tree.
#if defined(__cpp_lib_constexpr_vector)
constexpr std::size_t count_numbers(string_view text) {
  const auto all = parser.parse(text);
  std::size_t count = 0;
  for ([[maybe_unused]] const auto number : all.find_token("NUMBER")) {
    ++count;
  }
  return count;
}
CHECK(count_numbers("1 + 2 * (3 + 4)") == 4);
CHECK(!parser.try_parse(string_view{"1 + x"}));
#endif

TEST(Lark, ReadsTextsThatComeLater) {
  std::string text = "1 + 2";
  text += " * 3";
  const parse_tree made = parser.parse(text);
  EXPECT_EQ(made, tree);
  EXPECT_TRUE(parser.parse(text.c_str()) == tree);
  EXPECT_TRUE(parser.parse(string_view{text}) == tree);
  EXPECT_TRUE(parser.parse("1 + 2 * 3") == tree); // now it runs
  char buffer[5000] = "1 + 2 * 3";
  EXPECT_TRUE(parser.parse(buffer) == tree);
  EXPECT_TRUE(parser.try_parse(buffer));
  EXPECT_TRUE(parser.parse(text, std::string("sum")) == tree);
}

TEST(Lark, ItsTreesOwnTheirText) {
  parse_tree second = parser.parse("7");
  {
    const parse_tree first = parser.parse(std::string(40, ' ') + "1 + 22");
    second = first;
  }
  EXPECT_EQ(second.children()[1].value(), "22");
  EXPECT_EQ(second.children()[1].column(), 45U);
  const parse_tree third = std::move(second);
  EXPECT_EQ(third.children()[1].value(), "22");
  // A part of a tree can become one of its own.
  const parse_tree part = parser.parse("1 * 2 + 3 * 4").children()[0];
  EXPECT_EQ(part, parser.parse("1*2"));
  EXPECT_EQ(part.find_token("NUMBER").front(), "1");
  // What is taken out of a temporary tree takes the tree along.
  const auto last = parser.parse(std::string("1 + 333")).children()[-1];
  EXPECT_EQ(last.value(), "333");
  int count = 0;
  for (const auto at : parser.parse(std::string("4 * 4 + 4")).iter_subtrees()) {
    count += at.find_token("NUMBER").front() == "4" ? 1 : 0;
  }
  EXPECT_EQ(count, 2);
}

TEST(Lark, ReadsLongTexts) {
  std::string text = "0";
  for (int i = 1; i < 20000; ++i) {
    text += (i % 7 == 0 ? "\n+" : " +") + std::to_string(i);
  }
  const auto made = parser.parse(text);
  std::size_t count = 0;
  ctparsing::source_position place{};
  for (const auto number : made.find_token("NUMBER")) {
    ASSERT_EQ(number.value(), std::to_string(count));
    place = ctparsing::locate(text, number.start_pos(), place);
    ASSERT_EQ(number.line(), place.line);
    ASSERT_EQ(number.column(), place.column);
    ++count;
  }
  EXPECT_EQ(count, 20000U);
  // A line can end anywhere, too.
  for (std::size_t length = 250; length < 260; ++length) {
    const std::string spaces(length - 1, ' ');
    EXPECT_EQ(parser.parse(spaces + "1").end_column(), length + 1);
    EXPECT_EQ(parser.parse(spaces + "1").column(), length);
  }
}

TEST(Lark, ReadsDeepTexts) {
  const std::string open(20000, '(');
  const std::string close(20000, ')');
  EXPECT_EQ(parser.parse(open + "1" + close), "1");
  std::string text = "1";
  for (int i = 0; i < 5000; ++i) {
    text = "(" + text + ")+1";
  }
  const auto made = parser.parse(text);
  const std::string shown = made.pretty("");
  EXPECT_EQ(shown.substr(0, 8), "add\nadd\n");
  EXPECT_TRUE(made == parse_tree(made));
}

TEST(Lark, TakesAsMuchMemoryAsItNeeds) {
  EXPECT_TRUE(ctparsing::lark<pairs>::try_parse(std::string(300, 'a')));
  // A tree of 19531 nodes, made of nothing.
  static constexpr ctll::fixed_string nothing = "start: a a a a a\n"
                                                "a: b b b b b\n"
                                                "b: c c c c c\n"
                                                "c: d d d d d\n"
                                                "d: e e e e e\n"
                                                "e: f f f f f\n"
                                                "f:\n";
  std::size_t count = 0;
  for (const auto at :
       ctparsing::lark<nothing>::parse(string_view{}).iter_subtrees()) {
    count += at.is_tree() ? 1U : 0U;
  }
  EXPECT_EQ(count, 19531U);
  // The tree of a literal has room for about two nodes for each byte.
  EXPECT_THAT([] { (void)ctparsing::lark<nothing>::parse(""); },
              testing::ThrowsMessage<ctparsing::lark_error>(testing::HasSubstr(
                  "the text can be read in too many ways, or its tree is too "
                  "large")));
}

using testing::ElementsAre;

TEST(Lark, SaysWhatNoTerminalMatches) {
  try {
    (void)parser.parse(std::string("1 +\n 2 x 3"));
    FAIL() << "it has to throw";
  } catch (const ctparsing::unexpected_characters &error) {
    EXPECT_EQ(error.line(), 2U);
    EXPECT_EQ(error.column(), 4U);
    EXPECT_EQ(error.pos_in_stream(), 7U);
    EXPECT_EQ(error.get_context(), " 2 x 3\n   ^\n");
    EXPECT_THAT(error.expected(), ElementsAre("+", "*"));
    EXPECT_STREQ(error.what(), std::string(wrong.message()).c_str());
  }
  try {
    (void)ctparsing::lark<many>::parse(std::string("x"));
    FAIL() << "it has to throw";
  } catch (const ctparsing::unexpected_input &error) {
    EXPECT_EQ(error.expected().size(), 12U); // and no more, of 14
    EXPECT_EQ(error.expected()[11], "l");
  }
}

TEST(Lark, SaysThatTheTextEndsTooEarly) {
  try {
    (void)parser.parse(std::string("(1"));
    FAIL() << "it has to throw";
  } catch (const ctparsing::unexpected_eof &error) {
    EXPECT_EQ(error.line(), 1U);
    EXPECT_EQ(error.column(), 3U);
    EXPECT_EQ(error.get_context(), "(1\n  ^\n");
    EXPECT_EQ(error.expected().size(), 3U);
    EXPECT_STREQ(
        error.what(),
        "ctparsing: syntax error at line 1, column 3: unexpected end of "
        "input\n  (1\n    ^\nexpected: '+', '*', ')'");
  }
}

TEST(Lark, ThrowsWhatEveryoneCanCatch) {
  EXPECT_THROW((void)parser.parse("1 +"), ctparsing::unexpected_input);
  EXPECT_THROW((void)parser.parse("1 +"), ctparsing::lark_error);
  EXPECT_THROW((void)parser.parse("1 +"), std::exception);
  for (const string_view text : {"1", "x"}) {
    EXPECT_THAT(
        [text] { (void)parser.parse(text, "no"); },
        testing::ThrowsMessage<ctparsing::lark_error>(
            "ctparsing: the start rule 'no' is not defined in the grammar"));
  }
}

} // namespace
