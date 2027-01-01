#ifndef CTPARSING__AUTOMATON_MAKER__HPP
#define CTPARSING__AUTOMATON_MAKER__HPP

#include "automaton.hpp"
#include "dfa.hpp"
#include "lalr.hpp"
#include "lr_rules.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#endif

// Makes the tables of the fast parser (automaton.hpp) for a start rule of a
// grammar. Some grammars have none, because a terminal needs more than states.

namespace ctparsing::detail {

/// How many elements the arrays of these tables have.
struct automaton_counts {
  int lexer_count = 0;
  int parser_count = 0;
  int run_count = 0;
  int reduction_count = 0;
  int gap_count = 0;
  int symbol_count = 0;
  int lexer_width = 0;
  int parser_width = 0;
  int end_of_text = 0;
};

/// The memory for making them, which belongs to somebody else. What comes out
/// is in some of its arrays.
struct automaton_room {
  lr_rules_room rules;
  lalr_room parser;
  dfa_room lexer;
  parser_cell *rows; ///< of the parser
  reduction *reductions;
  int *first_gap;
  lr_gap *gaps;
  unsigned char *column_of;
  int most_cells; ///< in the rows of the parser
};

enum class automaton_problem : std::uint8_t {
  nothing,
  irregular, ///< a terminal needs the machine
  endless,   ///< the parser could go on for ever
  hard,      ///< it takes too long to find out
  overflow   ///< it needs more room
};

struct automaton_maker {
  const grammar_view &g;
  automaton_room room;
  lr_rules rules{room.rules, g};
  lalr_maker parser{room.parser, rules};
  lexer_maker lexer{room.lexer, g, room.rules.number};
  int gap_count = 0;
  bool has_choice = false; ///< One token isn't always enough to go on.
  automaton_problem problem = automaton_problem::nothing;

  constexpr automaton_maker(const automaton_room &memory,
                            const grammar_view &tables) noexcept
      : g{tables}, room{memory} {}

  constexpr void make(int start) noexcept {
    rules.make(start);
    if (!rules.overflow && !are_too_many()) {
      parser.make();
    }
    if (rules.overflow || are_too_many() || parser.overflow) {
      problem = automaton_problem::overflow;
      return;
    }
    if (parser.is_hard) {
      problem = automaton_problem::hard;
      return;
    }
    for (int i = 0; i < rules.production_count && goes_well(); ++i) {
      room.first_gap[i] = gap_count;
      write_gaps(rules.productions[i]);
      room.reductions[i] =
          reduction_of(rules.productions[i], gap_count - room.first_gap[i]);
    }
    take_shortcuts();
    lexer.begin();
    for (int i = 0; i < parser.states.count && goes_well(); ++i) {
      write_row(i);
    }
    for (int i = 0; i < parser.edge_count; ++i) {
      write_edge(parser.edges[i]);
    }
    if (has_choice && (parser.can_go_in_circles() || parser.is_hard)) {
      problem = automaton_problem::endless;
    }
    lexer.go_on();
    for (int i = 0; i < 256; ++i) {
      room.column_of[i] =
          static_cast<unsigned char>(automaton_view::first_class +
                                     (i < 128 ? lexer.classes.of_ascii[i] : 0));
    }
    goes_well();
  }

  constexpr automaton_counts counts() const noexcept {
    return {lexer.states.count * lexer.width,
            parser.states.count * parser.columns(),
            lexer.run_count,
            rules.production_count,
            gap_count,
            rules.symbol_count + 1,
            lexer.width,
            parser.columns(),
            rules.end_of_text};
  }

private:
  /// Whether the numbers in the tables are too small for these rules.
  constexpr bool are_too_many() const noexcept {
    constexpr int most = 0x7FFF;
    return g.prod_count > most || rules.symbol_count > most ||
           rules.length > most;
  }
  constexpr bool goes_well() noexcept {
    if (lexer.overflow) {
      problem = automaton_problem::overflow;
    }
    return problem == automaton_problem::nothing;
  }

  // Reductions

  constexpr leaves leaves_of(const lr_production &one) const noexcept {
    const int rule = rules.original[one.rule];
    if (one.rule == 0 || rule >= g.sym_count || g.syms[rule].splice ||
        g.syms[rule].inlined) {
      return leaves::children;
    }
    return g.syms[rule].cond && g.prods[one.from].alias_off < 0 ? leaves::one
                                                                : leaves::tree;
  }
  constexpr reduction reduction_of(const lr_production &one,
                                   int gaps) noexcept {
    if (gaps > 0xFF) {
      problem = automaton_problem::overflow;
    }
    return {static_cast<std::int16_t>(one.length),
            static_cast<std::int16_t>(one.rule),
            static_cast<std::int16_t>(one.from),
            static_cast<std::uint8_t>(gaps), leaves_of(one)};
  }

  /// Writes the gaps of a production, and the tokens that it has to take out
  /// again, from the left to the right.
  constexpr void write_gaps(const lr_production &one) noexcept {
    int next = one.first_gap;
    for (int at = 0; at <= one.length; ++at) {
      for (; next < one.first_gap + one.gap_count && rules.gaps[next].at == at;
           ++next) {
        add_gap(rules.gaps[next]);
      }
      if (at < one.length && rules.symbols[one.first + at].is_late) {
        add_gap({at, -1});
      }
    }
  }
  constexpr void add_gap(const lr_gap &gap) noexcept {
    if (gap_count == room.rules.most_symbols) {
      problem = automaton_problem::overflow;
      return;
    }
    room.gaps[gap_count++] = gap;
  }

  /// The production that is all that a state can do, or none.
  constexpr int only_end(int state) const noexcept {
    const int first = parser.first_end[state];
    return parser.first_edge[state] == parser.first_edge[state + 1] &&
                   parser.first_end[state + 1] == first + 1
               ? parser.ends[first].production
               : none;
  }
  /// Whether nobody sees that a production has been read.
  constexpr bool changes_nothing(int production) const noexcept {
    const lr_production &one = rules.productions[production];
    const int start = rules.symbols[0].number;
    if (one.length != 1 || has_gaps(production) || one.rule == start ||
        one.rule == 0) {
      return false;
    }
    const lr_symbol &symbol = rules.symbols[one.first];
    const leaves what = room.reductions[production].what;
    return what == leaves::children ||
           (what == leaves::one && leaves_one(symbol));
  }
  constexpr bool has_gaps(int production) const noexcept {
    return room.reductions[production].gap_count != 0;
  }
  /// Whether a production makes a tree of one token.
  constexpr bool wraps(int production) const noexcept {
    const lr_production &one = rules.productions[production];
    const lr_symbol &symbol = rules.symbols[one.first];
    const leaves what = room.reductions[production].what;
    return production <= wrap_mask && one.rule != 0 && one.length == 1 &&
           !has_gaps(production) && !rules.is_rule(symbol.number) &&
           (what == leaves::tree || (what == leaves::one && symbol.is_dropped));
  }
  /// Whether a symbol leaves one node in the tree, whatever it reads.
  constexpr bool leaves_one(const lr_symbol &symbol) const noexcept {
    const int original = rules.original[symbol.number];
    return !symbol.is_dropped && original < g.sym_count &&
           !g.syms[original].splice && !g.syms[original].inlined;
  }

  /// An edge to a state that only reads such a production can go on at once.
  constexpr void take_shortcuts() noexcept {
    for (int i = 0; i < parser.edge_count; ++i) {
      lr_edge &edge = parser.edges[i];
      int end = only_end(edge.to);
      for (int n = rules.production_count;
           n > 0 && end != none && changes_nothing(end); --n) {
        edge.to = behind(edge.from, end);
        end = only_end(edge.to);
      }
    }
  }
  /// The state behind the rule of a production that begins in a state.
  constexpr int behind(int from, int production) const noexcept {
    const int rule = rules.productions[production].rule;
    return parser.edges[parser.edge_from(from, rule)].to;
  }

  // Rows of the parser

  /// Writes what comes with each symbol, but not yet what comes after that.
  constexpr void write_row(int state) noexcept {
    parser_cell *const row = room.rows + state * parser.columns();
    if ((state + 1) * parser.columns() > room.most_cells) {
      problem = automaton_problem::overflow;
      return;
    }
    for (int i = parser.first_edge[state]; i < parser.first_edge[state + 1];
         ++i) {
      row[parser.edges[i].symbol].to = 1;
    }
    for (int i = parser.first_end[state]; i < parser.first_end[state + 1];
         ++i) {
      write_end(row, i);
    }
    const int end = only_end(state);
    row[0].then = end != none && !waits(rules.productions[end])
                      ? ~end * (wrap_mask + 1)
                      : lexer_state(row) * (wrap_mask + 1);
  }

  constexpr void write_edge(const lr_edge &edge) noexcept {
    parser_cell &cell = room.rows[edge.from * parser.columns() + edge.symbol];
    if (is_open(cell)) {
      return;
    }
    int to = edge.to;
    const int end = rules.is_rule(edge.symbol) ? none : only_end(to);
    const bool is_tree = end != none && wraps(end);
    if (is_tree) {
      to = behind(edge.from, end);
    }
    cell = {to * parser.columns() * 2 + (edge.keeps ? 1 : 0),
            room.rows[to * parser.columns()].then + (is_tree ? end : 0)};
  }

  /// Whether nobody knows where the parts of a production begin before the next
  /// token is there.
  constexpr bool waits(const lr_production &one) const noexcept {
    return one.length == 0 || one.rule == 0 ||
           (one.gap_count != 0 &&
            rules.gaps[one.first_gap + one.gap_count - 1].at == one.length);
  }

  /// A cell with two things to do. The parser gives up there, as with a token
  /// that can't come, but the lexer looks for it.
  static constexpr parser_cell open_choice{0, 1};
  static constexpr bool is_open(const parser_cell &cell) noexcept {
    return cell.to == 0 && cell.then != 0;
  }
  static constexpr bool is_wanted(const parser_cell &cell) noexcept {
    return cell.to != 0 || cell.then != 0;
  }

  constexpr void end_with(parser_cell &cell, int production) noexcept {
    const bool is_free = !is_wanted(cell);
    cell = is_free ? parser_cell{~production, 0} : open_choice;
    has_choice = has_choice || !is_free;
  }
  constexpr void write_end(parser_cell *row, int end) noexcept {
    const int production = parser.ends[end].production;
    if (production == 0) {
      end_with(row[rules.end_of_text], 0);
      return;
    }
    for (int symbol = 1; symbol <= rules.end_of_text; ++symbol) {
      if (parser.can_follow(end, symbol)) {
        end_with(row[symbol], production);
      }
    }
  }

  /// The state of the lexer that finds all tokens which a row has.
  constexpr int lexer_state(const parser_cell *row) noexcept {
    lexer.begin_state();
    for (int symbol = 1; symbol < rules.end_of_text; ++symbol) {
      if (is_wanted(row[symbol])) {
        add_terminal(rules.original[symbol], true);
      }
    }
    for (int i = 0; i < g.ignored_count; ++i) {
      const int symbol = rules.number[g.ignored[i]];
      if (symbol == 0 || !is_wanted(row[symbol])) {
        add_terminal(g.ignored[i], false);
      }
    }
    return lexer.end_state();
  }
  constexpr void add_terminal(int terminal, bool is_wanted) noexcept {
    if (lexer.is_regular_terminal(terminal)) {
      lexer.add_terminal(terminal, is_wanted);
    } else {
      problem = automaton_problem::irregular;
    }
  }
};

} // namespace ctparsing::detail

#endif
