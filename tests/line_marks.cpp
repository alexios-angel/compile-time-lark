// A program asks a tree for lines and columns, maybe in several threads at
// once.
#include <cstddef>
#include <ctparsing.hpp>
#include <gtest/gtest.h>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr ctll::fixed_string words = R"(
start: WORD+
WORD: /\w+/
%ignore /\s+/
)";
constexpr ctparsing::lark<words> parser;

/// Two words in each line, but only one in the first and in the last one.
std::string many_lines() {
  std::string text;
  for (int i = 0; i < 2000; ++i) {
    text += "word\n  word ";
  }
  return text;
}

void ask_for_words(const ctparsing::parse_tree &tree, int step) {
  for (int i = 0; i < 4000; i += step) {
    const auto word = tree.children()[i];
    EXPECT_EQ(word.line(), static_cast<std::size_t>(1 + (i + 1) / 2));
    EXPECT_EQ(word.column(), i == 0 ? 1U : i % 2 == 0 ? 8U : 3U);
  }
}

} // namespace

TEST(LineMarks, TellEachThreadThatAsks) {
  const auto tree = parser.parse(many_lines());
  std::vector<std::thread> all;
  for (const int step : {1, 3, 5, 7}) {
    all.emplace_back([&tree, step] { ask_for_words(tree, step); });
  }
  for (std::thread &one : all) {
    one.join();
  }
}

TEST(LineMarks, AreCountedAgainForAnotherTree) {
  const auto tree = parser.parse(many_lines());
  ask_for_words(tree, 999);
  auto copy = tree;
  ask_for_words(copy, 1000);
  copy = parser.parse("one\ntwo");
  EXPECT_EQ(copy.children()[1].line(), 2U);
  auto moved = parser.parse(many_lines());
  ask_for_words(moved, 1001);
  moved = ctparsing::parse_tree(tree);
  ask_for_words(moved, 1002);
}

TEST(LineMarks, SayWhereAWrongTextEnds) {
  const auto made = parser.try_parse(many_lines() + "!");
  ASSERT_FALSE(made);
  EXPECT_EQ(made.error().line, 2001U);
  EXPECT_EQ(made.error().column, 8U);
}
