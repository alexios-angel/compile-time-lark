#ifndef CTPARSING__BYTE_RUN__HPP
#define CTPARSING__BYTE_RUN__HPP

#include "../ctll/utilities.hpp"
#include "characters.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#include <cstring>
#if defined(_M_X64) && !defined(__clang__) && !defined(CTPARSING_NO_SIMD)
#include <emmintrin.h>
#include <intrin.h>
#endif
#endif

// Goes over a row of bytes that all leave the lexer in the same state, as in
// the middle of a string or a comment. A program that runs does that a block at
// a time: 32 bytes where the compiler may use AVX2, or else 16.
// CTPARSING_NO_SIMD asks for one byte at a time.
//
// The blocks began as those of notre: https://github.com/alexios-angel/notre

namespace ctparsing::detail {

/// A byte eight times.
constexpr std::uint64_t spread(int byte) noexcept {
  return static_cast<std::uint64_t>(byte) * 0x0101010101010101U;
}

/// The bytes that a row can have, as up to three ranges. Each number is there
/// eight times, for the blocks.
struct byte_run {
  enum how : std::uint8_t {
    slowly,  ///< there are too many ranges
    until,   ///< the row ends at one of up to three bytes
    within,  ///< all bytes of the row are in the ranges
    outside, ///< none of them is
    endless, ///< all bytes can be in the row
  };
  how kind;
  int count;
  std::uint64_t bits[3]; ///< to set first: with 0x20, `A` becomes `a`
  std::uint64_t low[3];
  std::uint64_t width[3]; ///< from the lowest to the highest byte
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

/// The ranges of a set, if they are no more than three.
constexpr byte_run ranges_of(ascii_set set, byte_run::how kind) noexcept {
  byte_run found{kind, 0, {}, {}, {}};
  while (!set.is_empty()) {
    if (found.count == 3) {
      return {byte_run::slowly, 3, {}, {}, {}};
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
  if (rest.is_empty()) {
    return {byte_run::endless, 0, {}, {}, {}};
  }
  byte_run found = ranges_of(rest, byte_run::outside);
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

#if defined(__GNUC__) && defined(__SSE2__) && !defined(CTPARSING_NO_SIMD)
#define CTPARSING_HAS_BLOCKS
#ifdef __AVX2__
inline constexpr int block_width = 32;
#else
inline constexpr int block_width = 16;
#endif

template <typename Number> struct block_of {
  using type __attribute__((vector_size(block_width))) = Number;
};
using block = block_of<unsigned char>::type;
using byte_mask = block_of<signed char>::type;

inline block load_block(const char *from) noexcept {
  block all;
  __builtin_memcpy(&all, from, sizeof(all));
  return all;
}
inline block fill_block(std::uint64_t eight) noexcept {
  return reinterpret_cast<block>(block_of<std::uint64_t>::type{} + eight);
}
/// A bit for each byte of a mask.
inline std::uint32_t bits_of(byte_mask which) noexcept {
  using chars = block_of<char>::type;
#ifdef __AVX2__
  return static_cast<std::uint32_t>(
      __builtin_ia32_pmovmskb256(reinterpret_cast<chars>(which)));
#else
  return static_cast<std::uint32_t>(
      __builtin_ia32_pmovmskb128(reinterpret_cast<chars>(which)));
#endif
}
#elif defined(_M_X64) && !defined(__clang__) && !defined(CTPARSING_NO_SIMD)
#define CTPARSING_HAS_BLOCKS
inline constexpr int block_width = 16;

/// MSVC has no operators for blocks.
struct block {
  __m128i all;
  friend block operator|(block one, block other) noexcept {
    return {_mm_or_si128(one.all, other.all)};
  }
  friend block operator-(block one, block other) noexcept {
    return {_mm_sub_epi8(one.all, other.all)};
  }
  friend block operator==(block one, block other) noexcept {
    return {_mm_cmpeq_epi8(one.all, other.all)};
  }
  friend block operator<=(block one, block other) noexcept {
    return {_mm_cmpeq_epi8(_mm_min_epu8(one.all, other.all), one.all)};
  }
};
using byte_mask = block;

inline block load_block(const char *from) noexcept {
  return {_mm_loadu_si128(reinterpret_cast<const __m128i *>(from))};
}
inline block fill_block(std::uint64_t eight) noexcept {
  return {_mm_set1_epi64x(static_cast<long long>(eight))};
}
inline std::uint32_t bits_of(byte_mask which) noexcept {
  return static_cast<std::uint32_t>(_mm_movemask_epi8(which.all));
}
#endif

#ifdef CTPARSING_HAS_BLOCKS
/// Finds the bytes that end a row, for one kind of it with some count of
/// ranges.
template <byte_run::how Kind, int Count> struct run_test {
  block bits[3];
  block low[3];
  block width[3];

  explicit run_test(const byte_run &run) noexcept {
    for (int i = 0; i < Count; ++i) {
      bits[i] = fill_block(run.bits[i]);
      low[i] = fill_block(run.low[i]);
      width[i] = fill_block(run.width[i]);
    }
  }

  byte_mask is_in(int i, block here) const noexcept {
    if constexpr (Kind == byte_run::until) {
      return here == low[i];
    } else {
      return ((here | bits[i]) - low[i]) <= width[i];
    }
  }
  byte_mask find(block here) const noexcept {
    byte_mask found = is_in(0, here);
    if constexpr (Count > 1) {
      found = found | is_in(1, here);
    }
    if constexpr (Count > 2) {
      found = found | is_in(2, here);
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
CTLL_FORCE_INLINE inline run_end go_over(const byte_run &run, const char *from,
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
CTLL_FORCE_INLINE inline run_end go_over(const byte_run &run, const char *from,
                                         const char *end) noexcept {
  return run.count == 1   ? go_over<Kind, 1>(run, from, end)
         : run.count == 2 ? go_over<Kind, 2>(run, from, end)
                          : go_over<Kind, 3>(run, from, end);
}
#endif

/// Goes over bytes of a row, up to its end or not that far.
CTLL_FORCE_INLINE inline run_end
go_over([[maybe_unused]] const byte_run &run, const char *from,
        [[maybe_unused]] const char *end) noexcept {
#ifdef CTPARSING_HAS_BLOCKS
  switch (run.kind) {
  case byte_run::until:
    return go_over<byte_run::until>(run, from, end);
  case byte_run::within:
    return go_over<byte_run::within>(run, from, end);
  case byte_run::outside:
    return go_over<byte_run::outside>(run, from, end);
  case byte_run::endless:
    return {end, true};
  default:
    break;
  }
#endif
  return {from, false};
}

} // namespace ctparsing::detail

#endif
