#ifndef CTPARSING__CHARACTERS__HPP
#define CTPARSING__CHARACTERS__HPP

#include "unicode_tables.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#include <string_view>
#endif

// Characters as Python's regexes see them. Texts are in UTF-8 and places in
// them are counted in bytes, but a terminal matches whole characters.

namespace ctparsing::detail {

/// There is no such character, part or limit.
inline constexpr int none = -1;

/// A character: its number in Unicode, and how many bytes it has.
struct character {
  int code;
  int size;
};

/// The byte at a place of a text.
constexpr int byte_at(std::string_view text, int at) noexcept {
  return static_cast<unsigned char>(text[static_cast<std::size_t>(at)]);
}

/// Reads the character at a place of a text. A byte that isn't UTF-8 is a
/// character of its own, and the same as no other one. Python does the same
/// when it reads a file with errors="surrogateescape".
constexpr character read_character(std::string_view text, int at) noexcept {
  const int first = byte_at(text, at);
  if (first < 0x80) {
    return {first, 1};
  }
  const int size = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
  bool good = first >= 0xC2 && first <= 0xF4 &&
              at + size <= static_cast<int>(text.size());
  int code = first & (0x7F >> size);
  for (int i = 1; good && i < size; ++i) {
    const int next = byte_at(text, at + i);
    good = (next & 0xC0) == 0x80;
    code = code * 64 + (next & 0x3F);
  }
  const int least = size == 4 ? 0x10000 : size == 3 ? 0x800 : 0x80;
  if (!good || code < least || code > 0x10FFFF ||
      (code >= 0xD800 && code <= 0xDFFF)) {
    return {0xDC00 + first, 1};
  }
  return {code, size};
}

/// Whether a text goes on with another one.
constexpr bool is_at(std::string_view text, int at,
                     std::string_view wanted) noexcept {
  const auto from = static_cast<std::size_t>(at);
  if (text.size() - from < wanted.size()) {
    return false;
  }
  std::size_t i = 0;
  while (i < wanted.size() && text[from + i] == wanted[i]) {
    ++i;
  }
  return i == wanted.size();
}

/// Gives the place of the character before a place, which must not be the begin
/// of the text.
constexpr int step_back(std::string_view text, int at) noexcept {
  int size = byte_at(text, at - 1) < 0x80 ? 1 : at < 4 ? at : 4;
  while (size > 1 && read_character(text, at - size).size != size) {
    --size;
  }
  return at - size;
}

/// The classes of characters that a regex can name: \w, \d and \s.
enum char_class : unsigned char { word = 1, digit = 2, space = 4 };

/// The kind of a character, by which the tables know it.
constexpr int kind_of(int code) noexcept {
  // Visual Studio 2019 takes a byte above 127 for a negative number while
  // compiling.
  const auto number = [](const unsigned char *at) noexcept {
    return (*at + 256) % 256;
  };
  const int row = code / 512;
  if (row >= kind_row_count) {
    return 0;
  }
  const unsigned char *const block =
      kind_blocks + number(kind_rows + row) * 64 + code / 16 % 32 * 2;
  return number(kind_numbers + (number(block) + number(block + 1) * 256) * 16 +
                code % 16);
}

/// The next letter that is the same but for its case. Behind the last of them
/// comes the first.
constexpr int next_case(int code) noexcept {
  return code + case_step_of_kind[kind_of(code)];
}

/// The letter in lower case.
constexpr int lower_case(int code) noexcept {
  return code + lower_step_of_kind[kind_of(code)];
}

/// Whether two characters are the same when their case doesn't matter.
constexpr bool is_same_letter(int one, int other) noexcept {
  int code = other;
  while (code != one && next_case(code) != other) {
    code = next_case(code);
  }
  return code == one;
}

/// The number of the lowest bit that is set. One has to be.
constexpr int lowest_bit(std::uint64_t bits) noexcept {
#ifdef __GNUC__
  return __builtin_ctzll(bits);
#else
  int at = 0;
  for (int half = 32; half > 0; half /= 2) {
    if (bits << (64 - half) == 0) {
      bits >>= half;
      at += half;
    }
  }
  return at;
#endif
}

/// Characters of ASCII, one bit for each. Other numbers below 128 can be in it
/// as well.
struct ascii_set {
  std::uint64_t low = 0;  ///< those below 64
  std::uint64_t high = 0; ///< the others

  constexpr bool has(int code) const noexcept {
    return ((code < 64 ? low : high) >> (code % 64) & 1U) != 0;
  }
  constexpr bool is_empty() const noexcept { return (low | high) == 0; }
  constexpr bool is_same(const ascii_set &other) const noexcept {
    return low == other.low && high == other.high;
  }
  /// The lowest one. There has to be one.
  constexpr int first() const noexcept {
    return low != 0 ? lowest_bit(low) : 64 + lowest_bit(high);
  }
  constexpr void add(const ascii_set &more) noexcept {
    low |= more.low;
    high |= more.high;
  }
  constexpr void add(int code) noexcept {
    (code < 64 ? low : high) |= std::uint64_t{1} << (code % 64);
  }
  constexpr void take(int code) noexcept {
    (code < 64 ? low : high) &= ~(std::uint64_t{1} << (code % 64));
  }
  /// Leaves only what another set has, too.
  constexpr void keep(const ascii_set &other) noexcept {
    low &= other.low;
    high &= other.high;
  }
  constexpr void remove(const ascii_set &other) noexcept {
    low &= ~other.low;
    high &= ~other.high;
  }
  /// Adds all characters from one to another. Those beyond ASCII are left out.
  constexpr void add(int first, int last) noexcept {
    low |= bits(first, last);
    high |= bits(first - 64, last - 64);
  }
  /// Adds each letter that is in the set in the other case, too.
  constexpr void fold() noexcept {
    constexpr std::uint64_t letters = 0x7FFFFFE;
    high |= (high & letters) << 32U | (high >> 32U & letters);
  }
  constexpr void invert() noexcept {
    low = ~low;
    high = ~high;
  }

private:
  static constexpr std::uint64_t bits(int first, int last) noexcept {
    first = first < 0 ? 0 : first;
    last = last > 63 ? 63 : last;
    return first > last ? 0 : ~std::uint64_t{0} >> (63 - last + first) << first;
  }
};

/// The characters of ASCII in a class. With the flag a, a regex takes fewer
/// spaces for one.
constexpr ascii_set ascii_of(char_class which, bool only_ascii) noexcept {
  ascii_set found{};
  switch (which) {
  case word:
    found.add('A', 'Z');
    found.add('_', '_');
    found.add('a', 'z');
    found.add('0', '9');
    break;
  case digit:
    found.add('0', '9');
    break;
  case space:
    found.add('\t', '\r');
    found.add(' ', ' ');
    if (!only_ascii) {
      found.add(0x1C, 0x1F);
    }
    break;
  }
  return found;
}

/// Whether a class has a character.
constexpr bool is_in_class(char_class which, int code,
                           bool only_ascii) noexcept {
  return code < 0x80
             ? ascii_of(which, only_ascii).has(code)
             : !only_ascii && (classes_of_kind[kind_of(code)] & which) != 0;
}

} // namespace ctparsing::detail

#endif
