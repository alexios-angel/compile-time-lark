// A program that runs goes over many bytes at once (byte_run.hpp). It has to
// stop where a loop over single bytes does.
#include <algorithm>
#include <cstddef>
#include <ctparsing/byte_run.hpp>
#include <gtest/gtest.h>
#include <random>
#include <string>

namespace {

using namespace ctparsing::detail;

/// Bytes that a row can have: some of ASCII, and perhaps all others.
struct row {
  ascii_set inside;
  bool others;

  bool has(int byte) const { return byte < 128 ? inside.has(byte) : others; }
};

/// Says how many bytes a row has if it begins here.
std::size_t length_of(const row &one, const std::string &text) {
  std::size_t at = 0;
  while (at < text.size() && one.has(static_cast<unsigned char>(text[at]))) {
    ++at;
  }
  return at;
}

/// Somebody has gone over a row with blocks of some width.
[[maybe_unused]] void expect_end(const row &one, const std::string &text,
                                 run_end stop, std::size_t width) {
  const auto at = static_cast<std::size_t>(stop.here - text.data());
  const std::size_t right = length_of(one, text);
  ASSERT_LE(at, right);
  if (stop.is_known) {
    ASSERT_EQ(at, right);
  } else {
    ASSERT_LT(text.size() - at, width);
  }
}

void expect_right_end(const row &one, const std::string &text) {
  const byte_run run = run_of(one.inside, one.others);
  const char *const begin = text.data();
  const char *const end = begin + text.size();
#if defined(CTPARSING_HAS_BLOCKS) || defined(CTPARSING_HAS_TABLES)
  expect_end(one, text, go_over(run, begin, end), 32);
#else
  ASSERT_EQ(go_over(run, begin, end).here, begin);
#endif
#ifdef CTPARSING_HAS_BLOCKS
  expect_end(one, text, go_by_ranges(run, begin, end), block_width);
#endif
#ifdef CTPARSING_HAS_TABLES
  if (has_tables()) {
    expect_end(one, text, go_by_table(run, begin, end), table_width);
  }
#endif
}

/// Puts each byte that isn't in the row between those that are. Says whether
/// anybody goes over such a row.
bool try_row(const row &one, std::mt19937 &random) {
  if (run_of(one.inside, one.others).kind == byte_run::slowly) {
    return false;
  }
  std::string text;
  for (int i = 0; text.size() < 300; i = (i + 1) % 256) {
    if (one.has(i)) {
      text += static_cast<char>(i);
    }
  }
  std::shuffle(text.begin(), text.end(), random);
  expect_right_end(one, text);
  for (int byte = 0; byte < 256; ++byte) {
    std::string other = text;
    other[random() % 200] = static_cast<char>(byte);
    SCOPED_TRACE(byte);
    expect_right_end(one, other);
  }
  return true;
}

ascii_set random_set(std::mt19937 &random) {
  ascii_set set{};
  for (auto i = static_cast<unsigned>(random() % 4); i < 4; ++i) {
    const int first = static_cast<int>(random() % 128);
    set.add(first, first + static_cast<int>(random() % 30));
  }
  if (random() % 2 == 0) {
    set.fold();
  }
  return set;
}

} // namespace

TEST(ByteRun, EndsWhereItShould) {
  std::mt19937 random{static_cast<unsigned>(GTEST_FLAG_GET(random_seed))};
  for (int i = 0; i < 2000 && !HasFatalFailure(); ++i) {
    ascii_set set = random_set(random);
    try_row({set, i % 2 == 0}, random);
    set.invert();
    try_row({set, i % 2 == 0}, random);
  }
}

TEST(ByteRun, GoesToTheEndIfNothingStopsIt) {
  std::mt19937 random{1};
  ascii_set all{};
  all.invert();
  EXPECT_TRUE(try_row({all, true}, random));
  EXPECT_TRUE(try_row({all, false}, random));
}

TEST(ByteRun, KnowsTheLettersOfNames) {
  std::mt19937 random{1};
  ascii_set name{};
  name.add('a', 'z');
  name.add('A', 'Z');
  name.add('0', '9');
  name.add('_');
  EXPECT_TRUE(try_row({name, false}, random));
  name.add('$');
  EXPECT_TRUE(try_row({name, false}, random));
  name.add('#');
  EXPECT_TRUE(try_row({name, false}, random)) << "# and $ are one range";
  name.add('.');
  EXPECT_FALSE(try_row({name, false}, random)) << "five ranges are too many";
}
