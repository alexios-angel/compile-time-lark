#ifndef CTPARSING__BYTE_RUN__HPP
#define CTPARSING__BYTE_RUN__HPP

#include "../ctll/utilities.hpp"
#include "blocks.hpp"
#include "characters.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#endif

// Goes over a row of bytes that all leave the lexer in the same state, as in
// the middle of a string or a comment. A program that runs does that a block at
// a time.
//
// There are two ways to see where a row ends. Bytes can be compared with the
// ranges that the row has. Or each byte is looked up in a table, which takes as
// long for all rows, and so a processor has nothing to guess. Each kind of
// processor begins with what it does best, because most rows are short.

#if defined(__GNUC__)
#define CTPARSING_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define CTPARSING_NOINLINE __declspec(noinline)
#else
#define CTPARSING_NOINLINE
#endif

namespace ctparsing::detail {

/// A byte eight times.
constexpr std::uint64_t spread(int byte) noexcept {
  return static_cast<std::uint64_t>(byte) * 0x0101010101010101U;
}

/// The bytes that a row can have, or those that end it, as a few ranges. Each
/// number is there eight times, for the blocks.
struct byte_run {
  static constexpr int most = 4; ///< `$`, `_`, digits and letters in a name
  enum how : std::uint8_t {
    slowly,  ///< there are too many ranges
    until,   ///< the row ends at one of some bytes
    within,  ///< all bytes of the row are in the ranges
    outside, ///< none of them is
    endless, ///< all bytes can be in the row
  };
  how kind;
  int count;
  std::uint64_t bits[most]; ///< to set first: with 0x20, `A` becomes `a`
  std::uint64_t low[most];
  std::uint64_t width[most]; ///< from the lowest to the highest byte

  /// The same bytes as a table: for each lower half of a byte, a bit for each
  /// upper half that makes it one of them. It is there twice, for blocks of 32.
  unsigned char halves[32];
  std::uint64_t these_end; ///< all bits if they end the row, or else none
};

/// Takes the lowest range out of a set that isn't empty. If all of it is there
/// in the other case as well, that goes with it. Only what lacks the bit 0x20
/// has another case: setting it would make a digit of a control character.
constexpr void take_range(ascii_set &from, byte_run &to) noexcept {
  const int low = from.first();
  int high = low;
  while (high < 127 && from.has(high + 1)) {
    ++high;
  }
  ascii_set other_case{};
  other_case.add(low | 0x20, high | 0x20);
  ascii_set missing = other_case;
  missing.remove(from);
  const bool has_both =
      low / 32 == high / 32 && low / 32 % 2 == 0 && missing.is_empty();
  ascii_set taken{};
  taken.add(low, high);
  if (has_both) {
    taken.add(other_case);
  }
  from.remove(taken);
  const int bits = has_both ? 0x20 : 0;
  to.bits[to.count] = spread(bits);
  to.low[to.count] = spread(low | bits);
  to.width[to.count++] = spread(high - low);
}

constexpr void write_halves(std::uint64_t set, int first,
                            byte_run &to) noexcept {
  for (; set != 0; set &= set - 1) {
    const int one = first + lowest_bit(set);
    unsigned char &half = to.halves[one % 16];
    half = static_cast<unsigned char>(half | 1 << one / 16);
    to.halves[one % 16 + 16] = half;
  }
}

/// The bytes of a set as ranges and as a table.
constexpr byte_run ranges_of(ascii_set set, byte_run::how kind) noexcept {
  byte_run found{kind, 0, {}, {}, {}, {}, 0};
  found.these_end = kind == byte_run::within ? 0 : ~std::uint64_t{0};
  write_halves(set.low, 0, found);
  write_halves(set.high, 64, found);
  while (!set.is_empty()) {
    if (found.count == byte_run::most) {
      found.kind = byte_run::slowly;
      return found;
    }
    take_range(set, found);
  }
  return found;
}

/// How to go over a row of these characters of ASCII, and perhaps of all
/// others.
constexpr byte_run run_of(const ascii_set &inside, bool others) noexcept {
  if (!others) {
    return ranges_of(inside, byte_run::within);
  }
  ascii_set rest = inside;
  rest.invert();
  byte_run found =
      ranges_of(rest, rest.is_empty() ? byte_run::endless : byte_run::outside);
  bool is_simple = found.kind == byte_run::outside;
  for (int i = 0; i < found.count; ++i) {
    is_simple = is_simple && found.width[i] == 0 && found.bits[i] == 0;
  }
  if (is_simple) {
    found.kind = byte_run::until;
  }
  return found;
}

/// Where a row ends, or how far somebody has looked for that.
struct run_end {
  const char *here;
  bool is_known;
};

#ifdef CTPARSING_HAS_BLOCKS
/// Finds the bytes that end a row, for one kind of it with some count of
/// ranges.
template <byte_run::how Kind, int Count> struct run_test {
  byte_block bits[Count];
  byte_block low[Count];
  byte_block width[Count];

  explicit run_test(const byte_run &run) noexcept {
    for (int i = 0; i < Count; ++i) {
      bits[i] = fill_block(run.bits[i]);
      low[i] = fill_block(run.low[i]);
      width[i] = fill_block(run.width[i]);
    }
  }

  byte_mask is_in(int i, byte_block here) const noexcept {
    if constexpr (Kind == byte_run::until) {
      return here == low[i];
    } else {
      return ((here | bits[i]) - low[i]) <= width[i];
    }
  }
  byte_mask find(byte_block here) const noexcept {
    byte_mask found = is_in(0, here);
    if constexpr (Count > 1) {
      found = found | is_in(1, here);
    }
    if constexpr (Count > 2) {
      found = found | is_in(2, here);
    }
    if constexpr (Count > 3) {
      found = found | is_in(3, here);
    }
    return found;
  }
  /// A bit for each byte that ends the row.
  std::uint32_t ends(byte_mask found) const noexcept {
    constexpr std::uint32_t all = ~0U >> (32 - block_width);
    return Kind == byte_run::within ? bits_of(found) ^ all : bits_of(found);
  }
};

/// Goes on to the end of a row, or to less than a block before the end of the
/// text.
template <byte_run::how Kind, int Count>
CTPARSING_ALWAYS_INLINE run_end go_by_ranges(const byte_run &run,
                                             const char *from,
                                             const char *end) noexcept {
  const run_test<Kind, Count> test{run};
  for (; end - from >= block_width; from += block_width) {
    const std::uint32_t found = test.ends(test.find(load_block(from)));
    if (found != 0) {
      return {from + lowest_bit(found), true};
    }
  }
  return {from, false};
}

template <byte_run::how Kind>
CTPARSING_ALWAYS_INLINE run_end go_by_ranges(const byte_run &run,
                                             const char *from,
                                             const char *end) noexcept {
  switch (run.count) {
  case 1:
    return go_by_ranges<Kind, 1>(run, from, end);
  case 2:
    return go_by_ranges<Kind, 2>(run, from, end);
  case 3:
    return go_by_ranges<Kind, 3>(run, from, end);
  default:
    return go_by_ranges<Kind, 4>(run, from, end);
  }
}

CTPARSING_ALWAYS_INLINE run_end go_by_ranges(const byte_run &run,
                                             const char *from,
                                             const char *end) noexcept {
  switch (run.kind) {
  case byte_run::until:
    return go_by_ranges<byte_run::until>(run, from, end);
  case byte_run::within:
    return go_by_ranges<byte_run::within>(run, from, end);
  case byte_run::outside:
    return go_by_ranges<byte_run::outside>(run, from, end);
  default:
    return {run.kind == byte_run::endless ? end : from, false};
  }
}
#endif

#ifdef CTPARSING_HAS_TABLES
/// For each upper half of a byte its bit in byte_run::halves. Those beyond
/// ASCII have none. It is there twice, as they are.
inline constexpr unsigned char upper_halves[32] = {
    1, 2, 4, 8, 16, 32, 64, 128, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 2, 4, 8, 16, 32, 64, 128, 0, 0, 0, 0, 0, 0, 0, 0};

/// The same by looking up each byte.
CTPARSING_FOR_TABLES run_end go_by_table(const byte_run &run, const char *from,
                                         const char *end) noexcept {
  const auto flip = static_cast<table_bits>(run.these_end);
  const table_block lower =
      load_table_block(reinterpret_cast<const char *>(run.halves));
  const table_block upper =
      load_table_block(reinterpret_cast<const char *>(upper_halves));
  for (; end - from >= table_width; from += table_width) {
    const table_block here = load_table_block(from);
    const table_bits found =
        zeros_of(look_up(lower, here) & look_up(upper, here >> 4)) ^ flip;
    if (found != 0) {
      return {from + lowest_bit(found) / bits_for_byte, true};
    }
  }
  return {from, false};
}
#endif

#if defined(CTPARSING_HAS_BLOCKS) || defined(CTPARSING_HAS_TABLES)
/// Goes over the first blocks of a row.
CTPARSING_ALWAYS_INLINE run_end begin_over(const byte_run &run,
                                           const char *from,
                                           const char *end) noexcept {
#if defined(CTPARSING_HAS_TABLES) && !defined(CTPARSING_ASKS_FOR_TABLES)
  return go_by_table(run, from, end);
#else
  return go_by_ranges(run, from, end);
#endif
}

/// Goes on in a long row, which is worth a call.
CTPARSING_NOINLINE inline run_end
go_on_over(const byte_run &run, const char *from, const char *end) noexcept {
#ifdef CTPARSING_ASKS_FOR_TABLES
  if (has_tables()) {
    return go_by_table(run, from, end);
  }
#endif
#ifdef CTPARSING_HAS_BLOCKS
  return go_by_ranges(run, from, end);
#else
  return go_by_table(run, from, end);
#endif
}
#endif

/// Goes over bytes of a row, up to its end or not that far.
CTPARSING_ALWAYS_INLINE run_end
go_over([[maybe_unused]] const byte_run &run, const char *from,
        [[maybe_unused]] const char *end) noexcept {
#if defined(CTPARSING_HAS_BLOCKS) || defined(CTPARSING_HAS_TABLES)
  constexpr int first_bytes = 128;
  const bool is_long = end - from > first_bytes;
  const run_end stop =
      begin_over(run, from, is_long ? from + first_bytes : end);
  return is_long && !stop.is_known ? go_on_over(run, stop.here, end) : stop;
#else
  return {from, false};
#endif
}

} // namespace ctparsing::detail

#endif
