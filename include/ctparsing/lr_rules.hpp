#ifndef CTPARSING__LR_RULES__HPP
#define CTPARSING__LR_RULES__HPP

#include "grammar.hpp"
#include "run_once.hpp"

// The rules of a grammar for a parser that looks only one token ahead.
//
// rule_maker.hpp makes a rule of each group. Before an optional part, such a
// parser would have to know whether it is there, although what comes behind may
// begin with the same token. So here the alternatives of a group become
// productions of the rule around it, one of them without the optional part, as
// in lark. Only loops stay rules of their own, and read at least one round.

CTPARSING_RUN_ONCE_BEGIN
namespace ctparsing::detail {

/// A production of these rules. Its symbols lie side by side, and behind the
/// last one is ~the production.
struct lr_production {
  int rule;  ///< the symbol on its left side
  int first; ///< where its symbols begin
  int length;
  int from;      ///< the production of the grammar that it comes from
  int first_gap; ///< where its gaps begin
  int gap_count;
};

/// A place in a production where an optional part isn't there, which leaves
/// some None in the tree.
struct lr_gap {
  int at;    ///< how many symbols come before it
  int nones; ///< or -1: the token that comes there has to be taken out again
};

/// A symbol in a production.
struct lr_symbol {
  int number;
  bool is_dropped; ///< whether its token is left out of the tree
  bool is_late;    ///< the same, but it has to be taken out again, because
                   ///< nobody knows that when it comes (lalr.hpp)
};

/// A place in the grammar, and where to go on behind that production.
struct lr_place {
  int item;
  int outer;
};

/// A way to go on that is still to be written out.
struct lr_choice {
  int what;   ///< 1 + a production, or ~a loop
  int outer;  ///< where to go on behind it
  int length; ///< how many symbols come before it
  int gaps;   ///< and how many gaps
  int ways;   ///< into how many productions all choices so far can lead
};

/// The memory for these rules, which belongs to somebody else.
struct lr_rules_room {
  int *number; ///< for each symbol of the grammar, and then for each loop that
               ///< can be missing: its symbol here, or 0
  int *original;         ///< for each symbol here: that of the grammar
  int *first_production; ///< for each symbol here, and one more
  lr_production *productions;
  lr_gap *gaps;
  lr_symbol *symbols;
  // For the production that is being written:
  lr_symbol *row;
  lr_gap *row_gaps;
  lr_place *places;
  lr_choice *choices;
  int most_productions; ///< how many elements these arrays have
  int most_symbols;     ///< and those for symbols, places and choices
};

/// A symbol is a number from 1 on. First come the terminals, in the order of
/// the grammar, then the end of the text, then the rules.
struct lr_rules : lr_rules_room {
  const grammar_view &g;
  int end_of_text = 0;  ///< its symbol
  int symbol_count = 0; ///< the last symbol
  int production_count = 0;
  int length = 0; ///< of all productions
  int gap_count = 0;
  bool overflow = false;

  constexpr lr_rules(const lr_rules_room &room,
                     const grammar_view &tables) noexcept
      : lr_rules_room{room}, g{tables} {}

  /// Writes all rules that the start rule needs. Production 0 is just that
  /// rule, and belongs to no other one.
  constexpr void make(int start) noexcept {
    number_terminals();
    add_symbol(number_of(start), false);
    add_production(0, none);
    for (int i = end_of_text + 1; i <= symbol_count && !overflow; ++i) {
      first_production[i] = production_count;
      write_rule(i, original[i]);
      first_production[i + 1] = production_count;
    }
  }

  constexpr bool is_rule(int symbol) const noexcept {
    return symbol > end_of_text;
  }
  /// Whether nobody knows where the parts of a production begin before the next
  /// token is there.
  constexpr bool waits(const lr_production &one) const noexcept {
    return one.length == 0 || one.rule == 0 ||
           (one.gap_count != 0 &&
            gaps[one.first_gap + one.gap_count - 1].at == one.length);
  }

private:
  /// More productions than this don't come out of one. The groups that are left
  /// then stay rules.
  static constexpr int most_ways = 32;

  int row_length = 0;
  int row_gap_count = 0;
  int place_count = 0;
  int choice_count = 0;

  constexpr void number_terminals() noexcept {
    for (int i = 0; i < g.rhs_count; ++i) {
      if (g.rhs_pool[i] >= 0 && g.syms[g.rhs_pool[i]].terminal) {
        number[g.rhs_pool[i]] = 1;
      }
    }
    for (int i = 0; i < g.sym_count; ++i) {
      if (number[i] != 0) {
        number[i] = ++symbol_count;
        original[symbol_count] = i;
      }
    }
    end_of_text = ++symbol_count;
    original[end_of_text] = none;
  }

  /// A rule gets its number when another one asks for it first.
  constexpr int number_of(int symbol) noexcept {
    if (number[symbol] == 0) {
      number[symbol] = ++symbol_count;
      original[symbol_count] = symbol;
    }
    return number[symbol];
  }

  // Groups and loops

  /// A loop is a rule that begins with itself.
  constexpr bool is_loop(int symbol) const noexcept {
    return g.syms[symbol].splice &&
           g.rhs_pool[g.prods[g.syms[symbol].first_prod - 1].rhs_off] == symbol;
  }
  /// 1 + the production with which a loop reads nothing. That is its last one,
  /// if it has one. Otherwise it is 0.
  constexpr int empty_round_of(int loop) const noexcept {
    int last = g.syms[loop].first_prod;
    while (g.prods[last - 1].next != 0) {
      last = g.prods[last - 1].next;
    }
    return g.prods[last - 1].rhs_len == 0 ? last : 0;
  }
  constexpr bool can_be_missing(int symbol) const noexcept {
    return is_loop(symbol) && empty_round_of(symbol) != 0;
  }

  // Productions

  constexpr void write_rule(int rule, int symbol) noexcept {
    if (symbol >= g.sym_count) { // a loop that can be missing
      row_length = 0;
      row_gap_count = 0;
      add_production(rule, none);
      add_symbol(number_of(symbol - g.sym_count), false);
      add_production(rule, none);
      return;
    }
    const int left_out = is_loop(symbol) ? empty_round_of(symbol) : 0;
    for (int p = g.syms[symbol].first_prod; p != 0; p = g.prods[p - 1].next) {
      if (p != left_out) {
        write_ways(rule, p);
      }
    }
  }

  /// Writes a production of the grammar once for each way through its groups.
  constexpr void write_ways(int rule, int production) noexcept {
    place_count = 0;
    choice_count = 0;
    bool is_end = follow({production, none, 0, 0, 1});
    while (!overflow) {
      if (is_end) {
        add_production(rule, production - 1);
      }
      if (choice_count == 0) {
        return;
      }
      lr_choice &newest = choices[choice_count - 1];
      const lr_choice way = newest;
      newest.what =
          way.what < 0 ? empty_round_of(~way.what) : g.prods[way.what - 1].next;
      choice_count -= newest.what == 0 ? 1 : 0;
      is_end = follow(way);
    }
  }

  /// Follows a way up to its end, or up to the next choice. Says whether it was
  /// the end.
  constexpr bool follow(const lr_choice &way) noexcept {
    row_length = way.length;
    row_gap_count = way.gaps;
    lr_place here{0, way.outer};
    if (way.what < 0) {
      add_symbol(number_of(~way.what), false);
      here = places[way.outer];
    } else {
      here.item = g.prods[way.what - 1].rhs_off;
      add_gap(g.prods[way.what - 1].nones);
    }
    while (g.rhs_pool[here.item] >= 0 || here.outer != none) {
      const int symbol = g.rhs_pool[here.item];
      const int ways = symbol < 0 ? 0 : way.ways * ways_through(symbol);
      if (symbol < 0) {
        here = places[here.outer];
      } else if (ways == 0 || ways > most_ways) {
        const int whole =
            can_be_missing(symbol) ? symbol + g.sym_count : symbol;
        add_symbol(number_of(whole), g.rhs_dropped[here.item++]);
      } else {
        add_choice(symbol, {here.item + 1, here.outer}, ways);
        return false;
      }
    }
    return true;
  }

  /// How many ways lead through a group, or 0 for all that isn't one.
  constexpr int ways_through(int symbol) const noexcept {
    if (!g.syms[symbol].splice) {
      return 0;
    }
    if (is_loop(symbol)) {
      return empty_round_of(symbol) != 0 ? 2 : 0;
    }
    int count = 0;
    for (int p = g.syms[symbol].first_prod; p != 0; p = g.prods[p - 1].next) {
      ++count;
    }
    return count;
  }

  constexpr void add_choice(int symbol, const lr_place &behind,
                            int ways) noexcept {
    if (place_count == most_symbols || choice_count == most_symbols) {
      overflow = true;
      return;
    }
    places[place_count] = behind;
    choices[choice_count++] = {is_loop(symbol) ? ~symbol
                                               : g.syms[symbol].first_prod,
                               place_count++, row_length, row_gap_count, ways};
  }

  constexpr void add_symbol(int symbol, bool is_dropped) noexcept {
    if (row_length == most_symbols) {
      overflow = true;
      return;
    }
    row[row_length++] = {symbol, is_dropped, false};
  }

  constexpr void add_gap(int nones) noexcept {
    if (nones != 0) {
      overflow = overflow || row_gap_count == most_symbols;
      row_gaps[overflow ? 0 : row_gap_count++] = {row_length, nones};
    }
  }

  /// Adds the production that is in `row`.
  constexpr void add_production(int rule, int from) noexcept {
    if (production_count == most_productions ||
        length + row_length >= most_symbols ||
        gap_count + row_gap_count > most_symbols) {
      overflow = true;
      return;
    }
    productions[production_count] = {rule, length,    row_length,
                                     from, gap_count, row_gap_count};
    length += copy_all(row, row_length, symbols + length);
    gap_count += copy_all(row_gaps, row_gap_count, gaps + gap_count);
    symbols[length++] = {~production_count++, false, false};
  }
};

} // namespace ctparsing::detail
CTPARSING_RUN_ONCE_END

#endif
