// Texts that need more than the usual memory. The parser then tries again with
// more and more of it.
#include "check.hpp"

#include <ctparsing.hpp>
#include <gtest/gtest.h>
#include <string>

// Each two of these can be one, so the chart has many more items than letters.
static constexpr ctll::fixed_string pairs = "start: start start | \"a\"\n";
static constexpr ctll::fixed_string letters = "aaaaaaaaaaaaaaaaaaaaaaaaa";
CHECK(ctparsing::is_valid<pairs, letters>);
static constexpr ctll::fixed_string more_letters =
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
CHECK(ctparsing::is_valid<pairs, more_letters>);

// A rule that calls itself at its end can end at each of these.
static constexpr ctll::fixed_string from_the_right =
    "start: \"a\" \",\" start | \"a\"\n";
static constexpr ctll::fixed_string list =
    "a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,"
    "a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a,a";
CHECK(ctparsing::is_valid<from_the_right, list>);

// Three trees for each letter.
static constexpr ctll::fixed_string chain = "start: a+\n"
                                            "a: b\n"
                                            "b: c\n"
                                            "c: \"x\"\n";
static constexpr ctll::fixed_string many =
    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";
CHECK(ctparsing::parse<chain, many>().child_count() == 70);

// Ten of them, as in a grammar with many levels of operators.
static constexpr ctll::fixed_string long_chain = "start: a+\n"
                                                 "a: b\n"
                                                 "b: c\n"
                                                 "c: d\n"
                                                 "d: e\n"
                                                 "e: f\n"
                                                 "f: g\n"
                                                 "g: h\n"
                                                 "h: i\n"
                                                 "i: j\n"
                                                 "j: \"x\"\n";
CHECK(ctparsing::is_valid<long_chain, many>);

// Trees of five times five times five and so on, made of nothing. With 781
// nodes that is fine. No compiler should have to make one of 19531.
static constexpr ctll::fixed_string empty_grammar = "start: a a a a a\n"
                                                    "a: b b b b b\n"
                                                    "b: c c c c c\n"
                                                    "c: d d d d d\n"
                                                    "d: e e e e e\n"
                                                    "e: f f f f f\n"
                                                    "f:\n";
static constexpr ctll::fixed_string empty_text = "";
static constexpr ctll::fixed_string from_b = "b";
CHECK(ctparsing::is_valid<empty_grammar, empty_text, from_b>);
CHECK(ctparsing::error_info<empty_grammar, empty_text>().kind ==
      ctparsing::error_kind::overflow);

// Four other ways for each letter, which the machine has to remember.
static constexpr ctll::fixed_string nested = "start: A\n"
                                             "A: /(?:(?:(?:a|b)|c)|d)*x/\n";
static constexpr ctll::fixed_string long_text =
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
    "a"
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
    "x";
CHECK(ctparsing::is_valid<nested, long_text>);

// The same when it runs, up to where there isn't enough even then.
TEST(Memory, GrowsWhenItRuns) {
  EXPECT_TRUE(ctparsing::debug::parse_runtime<pairs>(std::string(40, 'a')).ok);
  EXPECT_EQ(
      ctparsing::debug::parse_runtime<pairs>(std::string(1000, 'a')).error.kind,
      ctparsing::error_kind::overflow);
  const auto parsed =
      ctparsing::debug::parse_runtime<nested>(std::string(1000, 'd') + "x");
  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.tokens.size(), 1U);
  EXPECT_EQ(parsed.tokens[0].value.size(), 1001U);
}
