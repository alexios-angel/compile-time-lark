// A tree needs its text for as long as it is there. It gets a copy, or takes
// over what nobody else needs, or looks at what stays where it is.
#include <cstddef>
#include <ctparsing.hpp>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace {

using ctparsing::borrowed;

constexpr ctll::fixed_string words = R"(
start: WORD+
WORD: /\w+/
%ignore /\s+/
)";
constexpr ctparsing::lark<words> parser;

const std::string long_text =
    "one two three four five six seven eight nine ten";

const char *text_of(const ctparsing::parse_tree &tree) {
  return tree.where().text;
}
std::string last_word_of(const ctparsing::parse_tree &tree) {
  return std::string(tree.children()[-1].value());
}

} // namespace

TEST(TreeText, IsACopyIfSomebodyElseMayNeedIt) {
  std::string text = long_text;
  const auto tree = parser.parse(text);
  EXPECT_EQ(text, long_text);
  text.assign(text.size(), 'x');
  EXPECT_EQ(last_word_of(tree), "ten");
}

TEST(TreeText, IsTakenOverIfNobodyElseNeedsIt) {
  std::string text = long_text;
  const char *const where = text.data();
  const auto tree = parser.parse(std::move(text));
  EXPECT_EQ(text_of(tree), where);
  EXPECT_EQ(last_word_of(tree), "ten");
}

TEST(TreeText, StaysInPlaceWhenTheTreeMoves) {
  // A std::string has a text this short inside of itself.
  auto tree = parser.parse(std::string{"a b"});
  const char *const where = text_of(tree);
  const auto moved = std::move(tree);
  EXPECT_EQ(text_of(moved), where);
  EXPECT_EQ(last_word_of(moved), "b");
  EXPECT_EQ(parser.parse(std::string{"c d"}).children()[1].value(), "d");
}

TEST(TreeText, IsOnlyLookedAtIfItIsBorrowed) {
  std::string text = long_text;
  const auto tree = parser.parse(borrowed{text});
  EXPECT_EQ(text_of(tree), text.data());
  text.back() = 'a';
  EXPECT_EQ(last_word_of(tree), "tea");
  const borrowed again{text};
  EXPECT_EQ(last_word_of(parser.parse(again)), "tea");
}

TEST(TreeText, BelongsToACopyOfTheTree) {
  std::string text = long_text;
  const auto tree = parser.parse(borrowed{text});
  const auto copy = tree;
  ctparsing::parse_tree other = parser.parse("something else");
  other = tree;
  text.assign(text.size(), 'x');
  EXPECT_EQ(last_word_of(copy), "ten");
  EXPECT_EQ(last_word_of(other), "ten");
}

// Who borrows a temporary has nothing after that line.
static_assert(std::is_constructible_v<borrowed, std::string &>);
static_assert(std::is_constructible_v<borrowed, const char *>);
static_assert(!std::is_constructible_v<borrowed, std::string>);

TEST(TreeText, IsThereForTheError) {
  const auto made = parser.try_parse(std::string{"one two\nthree, four"});
  ASSERT_FALSE(made);
  EXPECT_EQ(made.error().line, 2U);
  EXPECT_EQ(made.error().column, 6U);
  const std::string text = "!";
  EXPECT_FALSE(parser.try_parse(borrowed{text}));
  EXPECT_THROW(parser.parse(borrowed{text}), ctparsing::unexpected_characters);
  EXPECT_THROW(parser.parse(std::string{"a !"}),
               ctparsing::unexpected_characters);
}

// Much of something

constexpr ctll::fixed_string lists = R"x(
list: "(" list* ")" | ITEM
ITEM: /\w/
%ignore " "
)x";
constexpr ctll::fixed_string list_start = "list";
constexpr ctparsing::lark<lists, list_start> list_parser;

std::string deep(std::size_t depth) {
  return std::string(depth, '(') + std::string(depth, ')');
}

TEST(TreeText, CanNestAsDeepAsItLikes) {
  for (const std::size_t depth : {1U, 62U, 63U, 64U, 65U, 128U, 100000U}) {
    const auto tree = list_parser.parse(deep(depth));
    EXPECT_EQ(tree.end_pos(), 2 * depth);
    std::size_t count = 0;
    for ([[maybe_unused]] const auto one : tree.iter_subtrees()) {
      ++count;
    }
    EXPECT_EQ(count, depth);
    EXPECT_FALSE(list_parser.try_parse(deep(depth) + ")"));
    EXPECT_FALSE(list_parser.try_parse("(" + deep(depth)));
  }
}

TEST(TreeText, CanHaveAsManyPartsAsItLikes) {
  for (const std::size_t count : {1U, 63U, 64U, 65U, 1000U, 100000U}) {
    const auto tree = list_parser.parse("(" + std::string(count, 'a') + ")");
    ASSERT_EQ(tree.children().size(), count);
    EXPECT_EQ(tree.children()[-1].children()[0].value(), "a");
    EXPECT_EQ(tree.children()[-1].start_pos(), count);
  }
}
