// Trees as values. tests/trees.cpp compares them with those of Python's lark.
#include "check.hpp"

#include <ctparsing.hpp>

#include <algorithm>
#include <gmock/gmock.h>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using ctparsing::node;
using std::string_view;

constexpr ctll::fixed_string grammar = R"x(
start: list+
list: "[" (item ("," item)*)? "]"
?item: NUMBER | list | pair
pair: NAME "=" item
NAME: /[^\W\d]+/
NUMBER: /[0-9]+/
%ignore /\s+/
)x";
constexpr ctparsing::lark<grammar> parser;

constexpr ctll::fixed_string text = "[1, [], \u00e9=[22, 3]]\n [x = 4]";
constexpr node tree = parser.parse<text>();
constexpr node first = tree.children()[0];
constexpr node pair = first.children()[2];

// names and texts
CHECK(tree.is_tree() && !tree.is_token());
CHECK(tree.data() == "start" && tree.type().empty());
CHECK(first.children()[0].is_token() && !first.children()[0].is_tree());
CHECK(first.children()[0].type() == "NUMBER");
CHECK(first.children()[0].data().empty());
CHECK(first.children()[0].value() == "1");
CHECK(pair.children()[0].value() == "\u00e9");

// a token is equal to its text, and a tree to none
CHECK(first.children()[0] == "1" && "1" == first.children()[0]);
CHECK(first.children()[0] != "2" && "2" != first.children()[0]);
CHECK(pair != "pair" && pair != "");
constexpr string_view one = first.children()[0];
CHECK(one == "1");

// children are counted from both ends
CHECK(tree.children().size() == 2 && !tree.children().empty());
CHECK(first.children()[1].children().empty());
CHECK(first.children()[-1].data() == "pair" && first.children()[-3] == "1");
CHECK(first.children().front() == "1" && first.children().back() == pair);
CHECK(first.children().begin()->value() == "1");

// all of them at once
constexpr bool unpacks() {
  const auto [name, value] = pair.children<2>();
  return name == "\u00e9" && value.data() == "list";
}
CHECK(unpacks());

// slices, as children[from:to] in Python
constexpr ctll::fixed_string digits_grammar = "start: /[0-9]/*";
constexpr ctll::fixed_string digits_text = "0123456789";
constexpr node digits = ctparsing::lark<digits_grammar>::parse<digits_text>();

template <typename List>
constexpr bool reads(const List &list, string_view wanted) {
  std::size_t i = 0;
  for (const auto child : list) {
    if (child != wanted.substr(i++, 1)) {
      return false;
    }
  }
  return i == wanted.size() && list.size() == i && list.empty() == (i == 0);
}
CHECK(reads(digits.children(), "0123456789"));
CHECK(reads(digits.children().slice(2), "23456789"));
CHECK(reads(digits.children().slice(-3), "789"));
CHECK(reads(digits.children().slice(2, 5), "234"));
CHECK(reads(digits.children().slice(2, -2), "234567"));
CHECK(reads(digits.children().slice(5, 2), ""));
CHECK(reads(digits.children().slice(-99, 99), "0123456789"));
CHECK(reads(digits.children().slice(99), ""));
CHECK(digits.children().slice(2, 5)[-1] == "4");

// walks and searches
template <typename Found>
constexpr bool finds(const Found &found, string_view names) {
  for (const auto at : found) {
    const string_view name = at.is_tree() ? at.data() : at.value();
    if (names.substr(0, name.size()) != name) {
      return false;
    }
    names.remove_prefix(name.size());
    names.remove_prefix(names.empty() ? 0 : 1);
  }
  return names.empty() && found.empty() == (found.begin() == found.end());
}
struct has_two {
  constexpr bool operator()(node at) const { return at.children().size() == 2; }
};
struct is_short {
  constexpr bool operator()(node at) const { return at.value().size() == 1; }
};
CHECK(finds(tree.iter_subtrees(), "list list pair list pair list start"));
CHECK(finds(tree.iter_subtrees_topdown(),
            "start list list pair list list pair"));
CHECK(finds(pair.iter_subtrees(), "list pair"));
CHECK(finds(pair.iter_subtrees_topdown(), "pair list"));
CHECK(finds(tree.find_data("pair"), "pair pair"));
CHECK(finds(tree.find_token("NUMBER"), "1 22 3 4"));
CHECK(finds(first.find_token("NUMBER"), "1 22 3"));
CHECK(finds(pair.find_token("NUMBER"), "22 3"));
CHECK(finds(tree.find_data("NUMBER"), "") && finds(tree.find_token("no"), ""));
CHECK(finds(tree.find_pred(has_two{}), "list pair pair start"));
CHECK(finds(tree.scan_values(is_short{}), "1 3 x 4"));
CHECK(tree.find_data("pair").front() == pair);
CHECK(tree.find_data("list").front() == first.children()[1]);
CHECK(tree.find_data("nothing").empty());

// places: bytes from 0, lines and columns from 1, and a column is a character
CHECK(tree.start_pos() == 0 && tree.end_pos() == text.size());
CHECK(pair.start_pos() == 8 && pair.end_pos() == 18);
CHECK(pair.line() == 1 && pair.column() == 9);
CHECK(pair.end_line() == 1 && pair.end_column() == 18);
constexpr node last = tree.children()[-1];
CHECK(last.line() == 2 && last.column() == 2);
CHECK(last.end_line() == 2 && last.end_column() == 9);

// trees are equal if their names, texts and children are
constexpr ctll::fixed_string spaced = "[ 1 ,[],\u00e9 = [22,3] ][x=4]";
CHECK(parser.parse<spaced>() == tree && !(parser.parse<spaced>() != tree));
constexpr ctll::fixed_string five = "[1, [], \u00e9=[22, 3]] [x = 5]";
CHECK(parser.parse<five>() != tree && !(parser.parse<five>() == tree));
constexpr ctll::fixed_string less = "[1, [], \u00e9=[22, 3]]";
CHECK(parser.parse<less>() != tree && parser.parse<less>() != first);
CHECK(parser.parse<less>().children()[0] == first);
constexpr ctll::fixed_string deep = "[1, [], \u00e9=[22, 3]] [[x = 4]]";
CHECK(parser.parse<deep>() != tree);

constexpr ctll::fixed_string nested = "[[]] []";
constexpr ctll::fixed_string side_by_side = "[[], []]";
CHECK(parser.parse<nested>() != parser.parse<side_by_side>());

constexpr ctll::fixed_string names_grammar = R"(
start: a | b | "1" X | "2" Y
a: "a"
b: "b"
X: "x"
Y: "x"
)";
using names = ctparsing::lark<names_grammar>;
constexpr ctll::fixed_string text_a = "a";
constexpr ctll::fixed_string text_b = "b";
constexpr ctll::fixed_string text_x = "1x";
constexpr ctll::fixed_string text_y = "2x";
CHECK(names::parse<text_a>() != names::parse<text_b>());
CHECK(names::parse<text_x>() != names::parse<text_y>());
CHECK(names::parse<text_x>() != names::parse<text_a>());

// an optional part [x] that isn't there leaves a None for each child
constexpr ctll::fixed_string calls_grammar = R"x(
start: call*
call: NAME "(" [NAME "=" NUMBER] ")" [NUMBER]
NAME: /[a-z]/
NUMBER: /[0-9]/
)x";
constexpr ctll::fixed_string calls_text = "f(a=1)g()2";
constexpr node calls = ctparsing::lark<calls_grammar>::parse<calls_text>();
constexpr node with_argument = calls.children()[0];
constexpr node without = calls.children()[1];
constexpr node missing = without.children()[1];
CHECK(with_argument.children().size() == 4 && without.children().size() == 4);
CHECK(with_argument.children()[2] == "1" && without.children()[3] == "2");
CHECK(missing.is_none() && !missing.is_token() && !missing.is_tree());
CHECK(!missing && without && without.children()[0]);
CHECK(!with_argument.is_none() && !without.children()[0].is_none());
CHECK(missing.data().empty() && missing.type().empty());
CHECK(missing.children().empty());
CHECK(missing == without.children()[2] && missing != without.children()[0]);
CHECK(missing == with_argument.children()[3] && missing != without);
CHECK(missing != "" && missing != "None");
CHECK(missing.start_pos() == 8 && missing.end_pos() == 8);
CHECK(with_argument.children()[3].start_pos() == 6);
CHECK(missing.repr() == "None" && missing.pretty() == "None\n");
CHECK(without.repr() == "Tree('call', [Token('NAME', 'g'), None, None, "
                        "Token('NUMBER', '2')])");

// what looks for names finds none of them, and scan_values() all
struct is_missing {
  constexpr bool operator()(node at) const { return at.is_none(); }
};
template <typename Found> constexpr int count_of(const Found &found) {
  int count = 0;
  for ([[maybe_unused]] const auto at : found) {
    ++count;
  }
  return count;
}
CHECK(calls.find_data("").empty() && calls.find_token("").empty());
CHECK(count_of(calls.iter_subtrees()) == 3);
CHECK(count_of(calls.find_pred(is_missing{})) == 0);
CHECK(count_of(calls.scan_values(is_missing{})) == 3);

// far more of them than the text has bytes
constexpr ctll::fixed_string many_grammar = "start: \"x\" [[A~40]~40]\n"
                                            "A: \"a\"";
constexpr ctll::fixed_string many_text = "x";
CHECK(count_of(ctparsing::lark<many_grammar>::parse<many_text>().children()) ==
      1600);

// printing
CHECK(pair.repr() == "Tree('pair', [Token('NAME', '\u00e9'), Tree('list', "
                     "[Token('NUMBER', '22'), Token('NUMBER', '3')])])");
CHECK(pair.repr() != "Tree('pair', [Token('NAME', '\u00e9'), Tree('list', "
                     "[Token('NUMBER', '22'), Token('NUMBER', '3')])]))");
CHECK(pair.pretty() == "pair\n  \u00e9\n  list\n    22\n    3\n");
CHECK(pair.pretty("-") == "pair\n-\u00e9\n-list\n--22\n--3\n");
CHECK(pair.pretty() != "pair\n  \u00e9\n  list\n    22\n    3");
CHECK("Token('NUMBER', '1')" == first.children()[0].repr());

TEST(Node, TurnsIntoStrings) {
  const std::string repr = last.repr();
  EXPECT_EQ(repr, "Tree('list', [Tree('pair', [Token('NAME', 'x'), "
                  "Token('NUMBER', '4')])])");
  const std::string pretty = last.pretty();
  EXPECT_EQ(pretty, "list\n  pair\n    x\n    4\n");
  const std::string value{first.children()[0].value()};
  EXPECT_EQ(value, "1");
  const std::string none = missing.repr();
  EXPECT_EQ(none, "None");
}

TEST(Node, GoesToStreams) {
  std::ostringstream out;
  out << last << '\n' << last.children()[0].children()[0] << '\n';
  out << last.pretty("") << last.repr();
  EXPECT_EQ(out.str(), "Tree('list', [Tree('pair', [Token('NAME', 'x'), "
                       "Token('NUMBER', '4')])])\nx\nlist\npair\nx\n4\n"
                       "Tree('list', [Tree('pair', [Token('NAME', 'x'), "
                       "Token('NUMBER', '4')])])");
  out.str("");
  out << missing;
  EXPECT_EQ(out.str(), "None");
}

TEST(Node, WorksWithAlgorithms) {
  const auto numbers = tree.find_token("NUMBER");
  const std::vector<node> all(numbers.begin(), numbers.end());
  ASSERT_EQ(all.size(), 4U);
  EXPECT_EQ(all[3].value(), "4");
  const auto children = first.children();
  EXPECT_EQ(std::count_if(children.begin(), children.end(),
                          [](node at) { return at.is_tree(); }),
            2);
}

using ctparsing::lark_error;
using testing::ThrowsMessage;

TEST(Node, SaysWhatIsWrong) {
  EXPECT_THAT([] { (void)tree.value(); },
              ThrowsMessage<lark_error>(
                  "ctparsing: a tree has no value, only a token has one"));
  EXPECT_THAT([] { [[maybe_unused]] const string_view no = tree; },
              ThrowsMessage<lark_error>(
                  "ctparsing: a tree has no value, only a token has one"));
  const auto no_value = ThrowsMessage<lark_error>(
      "ctparsing: an optional part [...] that isn't there has no value. Ask "
      "`if "
      "(child)` first, or write (...)? in the grammar, which leaves nothing in "
      "the tree");
  EXPECT_THAT([] { (void)missing.value(); }, no_value);
  EXPECT_THAT([] { [[maybe_unused]] const string_view no = missing; },
              no_value);
  EXPECT_THAT(
      [] { (void)tree.children()[2]; },
      ThrowsMessage<lark_error>("ctparsing: there is no child 2 among 2"));
  EXPECT_THAT(
      [] { (void)tree.children()[-3]; },
      ThrowsMessage<lark_error>("ctparsing: there is no child -3 among 2"));
  EXPECT_THAT(
      [] { (void)digits.children().slice(5, 5).front(); },
      ThrowsMessage<lark_error>("ctparsing: there is no child 0 among 0"));
  EXPECT_THAT(
      [] { (void)pair.children<3>(); },
      ThrowsMessage<lark_error>("ctparsing: a tree was expected to have 3 "
                                "children, and has 2"));
  EXPECT_THAT(
      [] { (void)pair.children<1>(); },
      ThrowsMessage<lark_error>("ctparsing: a tree was expected to have 1 "
                                "children, and has 2"));
  EXPECT_THAT([] { (void)tree.find_data("nothing").front(); },
              ThrowsMessage<lark_error>(
                  "ctparsing: nothing was found, so there is no first one"));
}

} // namespace

// clang 14 and 15 can't use the views of GCC's library.
#if defined(__cpp_lib_ranges) && !(defined(__clang__) && __clang_major__ < 16)
#include <ranges>

static_assert(std::ranges::forward_range<decltype(tree.children())>);
static_assert(std::ranges::forward_range<decltype(tree.find_data("pair"))>);

TEST(Node, WorksWithRanges) {
  const auto pairs = tree.find_data("pair");
  std::string all;
  for (const string_view name : pairs | std::views::transform([](node at) {
                                  return at.children()[0];
                                })) {
    all += name;
  }
  EXPECT_EQ(all, "\u00e9x");
}
#endif
