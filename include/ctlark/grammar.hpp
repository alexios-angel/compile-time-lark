#ifndef CTLARK__GRAMMAR__HPP
#define CTLARK__GRAMMAR__HPP

#include "program.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// The tables of a grammar: what compile.hpp makes of its text, and all that the
// parser knows of it.

namespace ctlark::detail {

/// A rule or a terminal. Names and texts lie in the grammar's pool.
struct csym {
  int name_off;
  int name_len;
  bool terminal;
  bool defined;
  bool imported;
  bool ignored;
  bool keyword; // terminals: a text without a name in the grammar
  int lit_off;  // terminals in use that are one text: that text (or -1)
  int lit_len;
  int prio;
  int pattern;        // terminals: root node id (-1 = not defined)
                      // rules: number of the template (-1 = is none)
  bool bang;          // rules: ! keep all tokens
  bool cond;          // rules: ? inline when a single child
  bool inlined;       // rules: name starts with _
  bool splice;        // rules: synthetic helper, always splice children
  int first_prod;     // rules: 1 + their first production
  int program;        // terminals in use: the root of the program
  ascii_set begins;   // terminals in use: what a match can begin with
  bool begins_beyond; // the same for characters beyond ASCII

  /// Whether this is a rule with parameters. Only what is made of it can match.
  constexpr bool is_template() const noexcept {
    return !terminal && pattern >= 0;
  }
  /// Whether a match of this terminal can begin with a byte.
  constexpr bool can_begin(int byte) const noexcept {
    return byte < 0x80 ? begins.has(byte) : begins_beyond;
  }
};

struct cprod {
  int lhs;
  int rhs_off;
  int rhs_len;
  int alias_off;
  int alias_len;
  int nones; // how many None it leaves for an optional part that isn't there
  int next;  // 1 + the next production of the same rule, 0 for the last
};

/// The tables as the parser reads them. They belong to somebody else.
struct grammar_view {
  const char *pool;
  const csym *syms;
  int sym_count;
  const cprod *prods;
  int prod_count;
  const int *rhs_pool;
  const bool *rhs_dropped;
  int rhs_count;
  const int *ignored;
  int ignored_count;
  const part *code;
  int code_count;
  const ascii_set *set_ascii;
  const bool *set_negative;
  const int *set_items;
  const int *item_low;
  const int *item_high;

  constexpr std::string_view pool_view(int off, int len) const noexcept {
    return std::string_view{pool + off, static_cast<std::size_t>(len)};
  }
  constexpr std::string_view name_of(int sym) const noexcept {
    return pool_view(syms[sym].name_off, syms[sym].name_len);
  }
  /// The name of a tree: the alias of its production, or else its rule.
  constexpr std::string_view name_of_tree(int production) const noexcept {
    const cprod &from = prods[production];
    return from.alias_off >= 0 ? pool_view(from.alias_off, from.alias_len)
                               : name_of(from.lhs);
  }

  constexpr int find_rule(std::string_view name) const noexcept {
    for (int i = 0; i < sym_count; ++i) {
      if (!syms[i].terminal && name_of(i) == name) {
        return syms[i].is_template() ? none : i;
      }
    }
    return none;
  }

  /// The name of a tree or of a terminal, if there is one, as it is in the
  /// pool.
  constexpr std::string_view find_tree(std::string_view name) const noexcept {
    for (int i = 0; i < prod_count; ++i) {
      if (name_of_tree(i) == name) {
        return name_of_tree(i);
      }
    }
    return {};
  }
  constexpr std::string_view
  find_terminal(std::string_view name) const noexcept {
    for (int i = 0; i < sym_count; ++i) {
      if (syms[i].terminal && name_of(i) == name) {
        return name_of(i);
      }
    }
    return {};
  }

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
                                     (high & class_only_ascii) != 0) !=
                             ((high & class_negative) != 0)) {
        return true;
      }
    }
    return false;
  }
};

/// The tables themselves, with as much room as Limits says.
template <typename Limits> struct grammar_arrays {
  using lim = Limits;

  char pool[static_cast<std::size_t>(lim::pool)]{};
  int pool_count = 0;
  csym syms[static_cast<std::size_t>(lim::syms)]{};
  int sym_count = 0;
  cprod prods[static_cast<std::size_t>(lim::prods)]{};
  int prod_count = 0;
  // The symbols of each production, and ~production after the last one.
  int rhs_pool[static_cast<std::size_t>(lim::rhs)]{};
  bool rhs_dropped[static_cast<std::size_t>(lim::rhs)]{};
  int rhs_count = 0;
  int ignored[static_cast<std::size_t>(lim::ignored)]{};
  int ignored_count = 0;

  part code[static_cast<std::size_t>(lim::code)]{};
  int code_count = 0;
  // The characters of ASCII in each set, for which nothing else counts, and its
  // items for all the others.
  ascii_set set_ascii[static_cast<std::size_t>(lim::sets)]{};
  bool set_negative[static_cast<std::size_t>(lim::sets)]{};
  int set_items[static_cast<std::size_t>(lim::sets) +
                1]{}; ///< where they begin
  int set_count = 0;
  // An item has all characters from its low to its high one. When low is
  // negative, it is the class -low, and high says how.
  int item_low[static_cast<std::size_t>(lim::items)]{};
  int item_high[static_cast<std::size_t>(lim::items)]{};
  int item_count = 0;

  constexpr grammar_view view() const noexcept {
    return {pool,     syms,        sym_count, prods,        prod_count,
            rhs_pool, rhs_dropped, rhs_count, ignored,      ignored_count,
            code,     code_count,  set_ascii, set_negative, set_items,
            item_low, item_high};
  }
};

/// As much room as the tables of a constant use. No array can be empty.
template <const auto &Made> struct exact_limits {
  static constexpr int pool = Made.pool_count + 1;
  static constexpr int syms = Made.sym_count + 1;
  static constexpr int prods = Made.prod_count + 1;
  static constexpr int rhs = Made.rhs_count + 1;
  static constexpr int ignored = Made.ignored_count + 1;
  static constexpr int code = Made.code_count + 1;
  static constexpr int sets = Made.set_count + 1;
  static constexpr int items = Made.item_count + 1;
};

template <typename T>
constexpr int copy_all(const T *from, int count, T *to) noexcept {
  for (int i = 0; i < count; ++i) {
    to[i] = from[i];
  }
  return count;
}

/// The tables of a constant without the room that they don't use.
template <const auto &Made> constexpr auto exact_tables() noexcept {
  const auto from = Made; // GCC 9 would copy it for each element
  grammar_arrays<exact_limits<Made>> to{};
  to.pool_count = copy_all(from.pool, from.pool_count, to.pool);
  to.sym_count = copy_all(from.syms, from.sym_count, to.syms);
  to.prod_count = copy_all(from.prods, from.prod_count, to.prods);
  to.rhs_count = copy_all(from.rhs_pool, from.rhs_count, to.rhs_pool);
  copy_all(from.rhs_dropped, from.rhs_count, to.rhs_dropped);
  to.ignored_count = copy_all(from.ignored, from.ignored_count, to.ignored);
  to.code_count = copy_all(from.code, from.code_count, to.code);
  to.set_count = copy_all(from.set_ascii, from.set_count, to.set_ascii);
  copy_all(from.set_negative, from.set_count, to.set_negative);
  copy_all(from.set_items, from.set_count + 1, to.set_items);
  to.item_count = copy_all(from.item_low, from.item_count, to.item_low);
  copy_all(from.item_high, from.item_count, to.item_high);
  return to;
}

} // namespace ctlark::detail

#endif
