#ifndef CTPARSING__CHAR_CLASSES__HPP
#define CTPARSING__CHAR_CLASSES__HPP

#include "grammar.hpp"
#include "run_once.hpp"

// The states of the lexer (dfa.hpp) know no characters, but only classes: all
// characters that no terminal tells apart are the same to them.
//
// Class 0 is for the bytes of characters beyond ASCII, which have to be read
// first. Then come the classes of ASCII, one class for each character beyond it
// that a terminal names, and at last those of all others. These differ only by
// the sets that they are in.

namespace ctparsing::detail {

using class_set = ascii_set;
inline constexpr int most_classes = 128;

/// A set that has some of the characters beyond ASCII, but not all.
struct wide_set {
  int set;
  bool any_case;
};

/// What tells the characters beyond ASCII apart.
struct wide_classes {
  static constexpr int most_named = 64;
  static constexpr int most_sets = 4;
  int first_named = 0; ///< the class of the first one that has its own
  int named_count = 0;
  int named[most_named]{};
  int set_count = 0;
  wide_set sets[most_sets]{};

  constexpr int class_of(const grammar_view &g, int code) const noexcept {
    for (int i = 0; i < named_count; ++i) {
      if (named[i] == code) {
        return first_named + i;
      }
    }
    int others = 0;
    for (int i = 0; i < set_count; ++i) {
      others |= g.has(sets[i].set, code, sets[i].any_case) ? 1 << i : 0;
    }
    return first_named + named_count + others;
  }
};

CTPARSING_RUN_ONCE_BEGIN
struct char_classes {
  const grammar_view &g;
  int count = 2;
  ascii_set ascii[most_classes]{{}, {~std::uint64_t{0}, ~std::uint64_t{0}}};
  unsigned char of_ascii[128]{};
  wide_classes wide{};
  bool overflow = false;

  constexpr void make() noexcept {
    bool any_case = false;
    for (int i = 0; i < g.code_count; ++i) {
      const part &me = g.code[i];
      if (me.kind == op::one_of) {
        split(g.set_ascii[me.a]);
        any_case = any_case || me.has(folds);
        beyond(me.a, me.has(folds));
      } else if (me.kind == op::text && me.has(folds)) {
        split_by_text(me);
      }
    }
    for (int letter = 'a'; any_case && letter <= 'z'; ++letter) {
      name_relatives(letter);
    }
    number_ascii();
    for (int i = 0; i < g.code_count && !overflow; ++i) {
      if (g.code[i].kind == op::text && !g.code[i].has(folds)) {
        take_out_letters(g.code[i]);
      }
    }
    wide.first_named = count;
    count += wide.named_count + (1 << wide.set_count);
    overflow = overflow || count > most_classes;
  }

  /// The classes of a character in a text.
  constexpr class_set of_letter(int code, const part &me) const noexcept {
    class_set found{};
    if (code < 0x80 && !me.has(folds)) {
      found.add(of_ascii[code]);
      return found;
    }
    int other = code;
    do {
      if (!is_apart(me, code, other)) {
        found.add(other < 0x80 ? of_ascii[other] : wide.class_of(g, other));
      }
      other = me.has(folds) ? next_case(other) : code;
    } while (other != code);
    return found;
  }

  constexpr class_set of_set(int set, bool any_case) noexcept {
    class_set found{};
    const ascii_set &all = g.set_ascii[set];
    for (int i = 1; i < wide.first_named; ++i) {
      if (((ascii[i].low & all.low) | (ascii[i].high & all.high)) != 0) {
        found.add(i);
      }
    }
    for (int i = 0; i < wide.named_count; ++i) {
      if (g.has(set, wide.named[i], any_case)) {
        found.add(wide.first_named + i);
      }
    }
    const int which = beyond(set, any_case);
    for (int i = 0; i < 1 << wide.set_count; ++i) {
      if (which == all_of_them || (which >= 0 && (i >> which & 1) != 0)) {
        found.add(wide.first_named + wide.named_count + i);
      }
    }
    return found;
  }

private:
  static constexpr int none_of_them = -1;
  static constexpr int all_of_them = -2;

  /// Makes two classes of each one that has some of these characters, but not
  /// all of them.
  constexpr void split(const ascii_set &by) noexcept {
    for (int i = count - 1; i > 0 && !overflow; --i) {
      const ascii_set &all = ascii[i];
      const ascii_set inside{all.low & by.low, all.high & by.high};
      if ((inside.low | inside.high) != 0 &&
          (inside.low != all.low || inside.high != all.high)) {
        take_out(inside, i);
      }
    }
  }
  /// Gives some characters of a class one of their own.
  constexpr void take_out(const ascii_set &some, int from) noexcept {
    if (count == most_classes) {
      overflow = true;
      return;
    }
    ascii[from].remove(some);
    ascii[count++] = some;
  }

  constexpr void number_ascii() noexcept {
    for (int i = 1; i < count; ++i) {
      number(ascii[i].low, 0, i);
      number(ascii[i].high, 64, i);
    }
  }
  constexpr void number(std::uint64_t bits, int first, int as) noexcept {
    for (; bits != 0; bits &= bits - 1) {
      of_ascii[first + lowest_bit(bits)] = static_cast<unsigned char>(as);
    }
  }

  /// Gives each letter of a text a class of its own.
  constexpr void take_out_letters(const part &me) noexcept {
    const std::string_view text = g.pool_view(me.a, me.b);
    for (int at = 0; at < me.b;) {
      const character one = read_character(text, at);
      at += one.size;
      if (one.code >= 0x80) {
        name(one.code);
        continue;
      }
      ascii_set alone{};
      alone.add(one.code);
      const int from = of_ascii[one.code];
      if (!ascii[from].is_same(alone)) {
        of_ascii[one.code] = static_cast<unsigned char>(count);
        take_out(alone, from);
      }
    }
  }

  /// Whether a part tells two cases of a letter apart.
  static constexpr bool is_apart(const part &me, int one, int other) noexcept {
    return one != other && me.has(only_ascii) && (one >= 0x80 || other >= 0x80);
  }

  constexpr void split_by_text(const part &me) noexcept {
    const std::string_view text = g.pool_view(me.a, me.b);
    for (int at = 0; at < me.b;) {
      const character one = read_character(text, at);
      at += one.size;
      split_by_letter(one.code, me);
    }
  }
  constexpr void split_by_letter(int code, const part &me) noexcept {
    ascii_set found{};
    int other = code;
    do {
      if (other < 0x80) {
        found.add(other);
      } else if (!is_apart(me, code, other)) {
        name(other);
      }
      other = me.has(folds) ? next_case(other) : code;
    } while (other != code);
    split(found);
  }

  /// Gives a character beyond ASCII a class of its own.
  constexpr void name(int code) noexcept {
    for (int i = 0; i < wide.named_count; ++i) {
      if (wide.named[i] == code) {
        return;
      }
    }
    if (wide.named_count == wide.most_named) {
      overflow = true;
      return;
    }
    wide.named[wide.named_count++] = code;
  }
  /// A few letters beyond ASCII are the same as one of ASCII in another case.
  constexpr void name_relatives(int letter) noexcept {
    for (int other = next_case(letter); other != letter;
         other = next_case(other)) {
      if (other >= 0x80) {
        name(other);
      }
    }
  }

  /// Says whether a set has all characters beyond ASCII that nobody names, or
  /// none of them, or else which of the wide sets it is.
  constexpr int beyond(int set, bool any_case) noexcept {
    bool some = false;
    bool all = false;
    int classes = 0; // that it has, and from bit 4 on those that it hasn't
    for (int i = g.set_items[set]; i < g.set_items[set + 1]; ++i) {
      const int low = g.item_low[i];
      const int high = g.item_high[i];
      const bool is_negative = low < 0 && (high & class_negative) != 0;
      if (low >= 0) {
        some = some || high >= 0x80;
        all = all || (low <= 0x80 && high >= 0x10FFFF);
      } else if ((high & class_only_ascii) != 0) {
        all = all || is_negative;
      } else {
        classes |= is_negative ? -low * 16 : -low;
      }
    }
    if (all || (classes & classes >> 4) != 0) {
      return g.set_negative[set] ? none_of_them : all_of_them;
    }
    if (some || classes != 0) {
      return find_wide(set, any_case);
    }
    return g.set_negative[set] ? all_of_them : none_of_them;
  }

  constexpr int find_wide(int set, bool any_case) noexcept {
    for (int i = 0; i < wide.set_count; ++i) {
      if (wide.sets[i].any_case == any_case && is_same(wide.sets[i].set, set)) {
        return i;
      }
    }
    if (wide.set_count == wide.most_sets) {
      overflow = true;
      return none_of_them;
    }
    wide.sets[wide.set_count] = {set, any_case};
    return wide.set_count++;
  }

  constexpr bool is_same(int one, int other) const noexcept {
    const int first = g.set_items[one];
    const int second = g.set_items[other];
    const int length = g.set_items[one + 1] - first;
    int i = 0;
    while (i < length && g.item_low[first + i] == g.item_low[second + i] &&
           g.item_high[first + i] == g.item_high[second + i]) {
      ++i;
    }
    return i == length && g.set_items[other + 1] - second == length &&
           g.set_negative[one] == g.set_negative[other];
  }
};
CTPARSING_RUN_ONCE_END

} // namespace ctparsing::detail

#endif
