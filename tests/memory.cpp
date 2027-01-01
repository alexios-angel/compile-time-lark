// Texts that need more than the usual memory. The parser then tries again with
// more of it.
#include "check.hpp"

#include <ctlark.hpp>
#include <gtest/gtest.h>
#include <string>

// Each two of these can be one, so the chart has many more items than letters.
static constexpr ctll::fixed_string pairs = "start: start start | \"a\"\n";
static constexpr ctll::fixed_string letters = "aaaaaaaaaaaaaaaaaaaaaaaaa";
CHECK(ctlark::is_valid<pairs, letters>);

// Three trees for each letter.
static constexpr ctll::fixed_string chain = "start: a+\n"
                                            "a: b\n"
                                            "b: c\n"
                                            "c: \"x\"\n";
static constexpr ctll::fixed_string many =
    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";
CHECK(ctlark::parse<chain, many>().child_count() == 70);

// Four other ways for each letter, which the machine has to remember.
static constexpr ctll::fixed_string nested = "start: A\n"
                                             "A: /(?:(?:(?:a|b)|c)|d)*x/\n";
static constexpr ctll::fixed_string long_text =
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
    "a"
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
    "x";
CHECK(ctlark::is_valid<nested, long_text>);

// The same when it runs, up to where there isn't enough even then.
TEST(Memory, GrowsWhenItRuns) {
  EXPECT_TRUE(ctlark::debug::parse_runtime<pairs>(std::string(40, 'a')).ok);
  EXPECT_EQ(
      ctlark::debug::parse_runtime<pairs>(std::string(1000, 'a')).error.kind,
      ctlark::error_kind::overflow);
  const auto parsed =
      ctlark::debug::parse_runtime<nested>(std::string(1000, 'd') + "x");
  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.tokens.size(), 1U);
  EXPECT_EQ(parsed.tokens[0].value.size(), 1001U);
}
