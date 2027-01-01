// How terminals match, where lark has nothing to say: bytes that aren't UTF-8,
// and what would take Python longer than anyone waits.
#include "check.hpp"
#include "matches.hpp"

#include <gtest/gtest.h>
#include <string>

static constexpr ctll::fixed_string bytes = "start: T0 | T1 | T2 | T3\n"
                                            "T0: /./\n"
                                            "T1: /[^a]+/\n"
                                            "T2: /\\xFF/\n"
                                            "T3: /\\w/\n";
CHECK(matches<bytes>("\303\277", 0, {2, 2, 2, 2})); // U+00FF
CHECK(matches<bytes>("\360\237\230\200", 0, {4, 4, -1, -1}));
// A byte that isn't UTF-8 is a character that is like no other one.
CHECK(matches<bytes>("\377", 0, {1, 1, -1, -1}));
CHECK(matches<bytes>("\303", 0, {1, 1, -1, -1}));
CHECK(matches<bytes>("\303a", 0, {1, 1, -1, -1}));
CHECK(matches<bytes>("\342\202a", 0, {1, 2, -1, -1}));
CHECK(matches<bytes>("\300\200", 0, {1, 2, -1, -1}));         // 0 in two bytes
CHECK(matches<bytes>("\355\240\200", 0, {1, 3, -1, -1}));     // U+D800
CHECK(matches<bytes>("\364\220\200\200", 0, {1, 4, -1, -1})); // U+110000

// There are too many ways to share the letters out between these loops to try
// them all.
static constexpr ctll::fixed_string loops = "start: T0 | T1 | T2 | T3\n"
                                            "T0: /(?:a+)+b/\n"
                                            "T1: /(?:a|aa)+b/\n"
                                            "T2: (\"a\"+)+ \"b\"\n"
                                            "T3: /(?:(?:a+?)*x?)+b/\n";
CHECK(matches<loops>(
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 0,
    {-1, -1, -1, -1}));
CHECK(matches<loops>(
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab", 0,
    {60, 60, 60, 60}));
static constexpr ctll::fixed_string in_optional = "start: T0\n"
                                                  "T0: /(?:(?:a+)+b)?c/\n";
CHECK(matches<in_optional>(
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab", 0, {-1}));

// When it runs, a text can be long.
TEST(Machine, StaysQuickOnLongTexts) {
  static constexpr ctll::fixed_string grammar = "start: A | B\n"
                                                "A: /(?:a+)+b/\n"
                                                "B: /[ab]+c/\n";
  const auto parse = [](const std::string &text) {
    return ctparsing::debug::parse_runtime<grammar, 20001>(text);
  };
  std::string text(20000, 'a');
  EXPECT_EQ(parse(text).error.kind, ctparsing::error_kind::lex);
  text += 'c';
  EXPECT_TRUE(parse(text).ok);
}
