#ifndef CTLARK__PROGRAM__HPP
#define CTLARK__PROGRAM__HPP

#include "characters.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstdint>
#endif

// What becomes of a terminal: a program for the machine in machine.hpp.
//
// It is a tree that lies in an array, and every part of it has a number. What
// is inside of a part has a smaller number than the part. The programs of all
// terminals are in the same arrays.
//
// This and the machine began as those of notre, which matches the regexes of
// PCRE2: https://github.com/alexios-angel/notre

namespace ctlark::detail {

/// What a part does. The numbers a and b say more.
enum class op : std::uint8_t {
  text,       ///< takes the b bytes from a on in the pool
  one_of,     ///< takes a character of set a
  loop,       ///< does what is inside, a to b times. A negative b is ~the
              ///< number of a loop without a limit
  either,     ///< does one of the branches inside
  branch,     ///< a row of parts in part a, which is an either or a test
  group,      ///< what is inside is group a
  atomic,     ///< does what is inside, only in the first way that matches
  look,       ///< looks whether what is inside is here
  test,       ///< does the first branch if group a is set, or else the second
  again,      ///< takes what group a has taken
  back,       ///< goes a characters back
  word_edge,  ///< \b
  text_begin, ///< \A
  text_end,   ///< \Z
  line_begin, ///< ^
  line_end,   ///< $
  whole,      ///< all of a terminal, which has a groups that parts ask for,
              ///< and b loops without a limit
};

/// What else there is to say about a part.
enum trait : std::uint8_t {
  lazy = 1,       ///< a loop that takes as few rounds as it can
  possessive = 2, ///< a loop that never gives a round back
  negative = 4,   ///< what is inside of a look must not be here
  behind = 8,     ///< a look at what comes before
  simple = 16,    ///< a loop over a part that takes one character
};

/// The flags of a regex. No part needs the last two: they only say how to read
/// one, and that a regex knows all of Unicode, which it does anyway.
enum mode : std::uint8_t {
  folds = 1,      ///< i: upper case is the same as lower case
  lines = 2,      ///< m: ^ and $ find the begin and the end of lines
  dot_all = 4,    ///< s: a dot takes the end of a line, too
  only_ascii = 8, ///< a: \w, \d, \s and the flag i know only ASCII
  verbose = 16,   ///< x: white space and comments mean nothing
  unicode = 32,   ///< u
};

/// A part of a program, and where to go on.
struct part {
  op kind;
  std::uint8_t traits;
  std::uint8_t modes;
  int a;
  int b;
  int first; ///< the first part inside, or ~itself when there is none
  int next;  ///< the part behind it, or ~the one around it, if it is the last

  constexpr bool has(trait which) const noexcept {
    return (traits & which) != 0;
  }
  constexpr bool has(mode which) const noexcept { return (modes & which) != 0; }
};

/// How many groups a terminal can have.
inline constexpr int most_groups = 100;
/// How many loops without a limit a terminal can have.
inline constexpr int most_loops = 256;

/// The programs of the terminals.
template <int Parts, int Sets, int Items> struct programs {
  static constexpr int part_room = Parts;
  static constexpr int set_room = Sets;
  static constexpr int item_room = Items;

  part code[static_cast<std::size_t>(Parts)]{};
  int code_count = 0;

  // The characters of ASCII in each set, for which nothing else counts, and its
  // items for all the others.
  ascii_set set_ascii[static_cast<std::size_t>(Sets)]{};
  bool set_negative[static_cast<std::size_t>(Sets)]{};
  int set_items[static_cast<std::size_t>(Sets) + 1]{}; ///< where they begin
  int set_count = 0;

  // An item has all characters from its low to its high one. When low is
  // negative, it is the class -low, and high says how.
  static constexpr int is_negative = 1;
  static constexpr int is_only_ascii = 2;
  int item_low[static_cast<std::size_t>(Items)]{};
  int item_high[static_cast<std::size_t>(Items)]{};
  int item_count = 0;

  /// Whether a set has a character.
  constexpr bool has(int set, int code_of_it, bool any_case) const noexcept {
    if (code_of_it < 0x80) {
      return set_ascii[set].has(code_of_it);
    }
    bool found = names(set, code_of_it, true);
    for (int other = next_case(code_of_it);
         any_case && !found && other != code_of_it; other = next_case(other)) {
      found = names(set, other, false);
    }
    return found != set_negative[set];
  }

  /// Whether an item of a set has a character. A class counts only for the
  /// character that is in the text, and not for the same letter in another
  /// case.
  constexpr bool names(int set, int character, bool is_itself) const noexcept {
    for (int i = set_items[set]; i < set_items[set + 1]; ++i) {
      const int low = item_low[i];
      const int high = item_high[i];
      if (low >= 0 ? character >= low && character <= high
                   : is_itself &&
                         is_in_class(static_cast<char_class>(-low), character,
                                     (high & is_only_ascii) != 0) !=
                             ((high & is_negative) != 0)) {
        return true;
      }
    }
    return false;
  }
};

} // namespace ctlark::detail

#endif
