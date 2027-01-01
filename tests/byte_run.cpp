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

void expect_right_end(const row &one, const std::string &text) {
  const char *const end = text.data() + text.size();
  const run_end stop =
      go_over(run_of(one.inside, one.others), text.data(), end);
  const auto at = static_cast<std::size_t>(stop.here - text.data());
  const std::size_t right = length_of(one, text);
  ASSERT_LE(at, right);
  if (stop.is_known) {
    ASSERT_EQ(at, right);
  }
#ifdef CTPARSING_HAS_BLOCKS
  ASSERT_TRUE(stop.is_known || text.size() - at < block_width);
#endif
}

/// Puts each byte that isn't in the row between those that are.
void try_row(const row &one, std::mt19937 &random) {
  if (run_of(one.inside, one.others).kind == byte_run::slowly) {
    return;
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
    other[random() % 100] = static_cast<char>(byte);
    SCOPED_TRACE(byte);
    expect_right_end(one, other);
  }
}

ascii_set random_set(std::mt19937 &random) {
  ascii_set set{};
  for (auto i = static_cast<unsigned>(random() % 3); i < 3; ++i) {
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
  try_row({all, true}, random);
  try_row({all, false}, random);
}
