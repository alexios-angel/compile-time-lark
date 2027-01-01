#ifndef CTPARSING__AUTOMATON_MEMORY__HPP
#define CTPARSING__AUTOMATON_MEMORY__HPP

#include "automaton_maker.hpp"
#include "run_once.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#endif

// The tables of the fast parser as a constant, and the memory for making them.
//
// Most grammars need a small part of what the worst one of the same length
// would. So the first try gets what is usual, and the next one four times as
// much.

CTPARSING_RUN_ONCE_BEGIN
namespace ctparsing::detail {

/// The sizes of the memory for making tables.
struct automaton_sizes {
  int grammar_symbols;
  int parts;
  int symbols;
  int productions;
  int items;
  int states;
  int edges;
  int links;
  int set_words;
  int places;
  int ways;
  int lexer_states;
  int lexer_edges;
  int members;
  int lexer_numbers;
};

inline constexpr int last_automaton_level = 2;
inline constexpr int most_lexer_runs = 32;
/// The number of a row has this much room in a cell of the parser.
inline constexpr int most_lexer_numbers = (1 << (31 - wrap_bits)) - 1;

/// In how many places all programs take a character.
constexpr int places_of(const grammar_view &g) noexcept {
  int count = 0;
  for (int i = 0; i < g.code_count; ++i) {
    const part &me = g.code[i];
    const bool counts = me.kind == op::loop && me.has(simple);
    const int rounds = me.b < 0 ? me.a : me.b;
    count += me.kind == op::text                ? me.b
             : counts && rounds <= most_counted ? rounds + 1
                                                : 1;
  }
  return count;
}

constexpr automaton_sizes sizes_of(const grammar_view &g, int level) noexcept {
  const int times = level == 0 ? 1 : level == 1 ? 4 : 16;
  const int width = g.rhs_count + 16;
  automaton_sizes sizes{};
  sizes.grammar_symbols = g.sym_count + 1;
  sizes.parts = g.code_count + 1;
  sizes.symbols = 2 * g.sym_count + 3;
  sizes.productions = (2 * g.prod_count + 16) * times;
  sizes.items = 4 * width * times;
  sizes.states = 2 * width * times;
  sizes.edges = 6 * width * times;
  sizes.links = 16 * width * times;
  sizes.set_words = 3 * sizes.edges * (g.sym_count / 64 + 1);
  sizes.places = places_of(g) + 1;
  sizes.ways = (4 * sizes.places + 64) * times;
  sizes.lexer_states = (2 * sizes.places + 32) * times;
  sizes.lexer_edges = 4 * sizes.lexer_states;
  sizes.members = 8 * sizes.lexer_states;
  sizes.lexer_numbers = 64 * sizes.lexer_states;
  if (sizes.lexer_numbers > most_lexer_numbers) {
    sizes.lexer_numbers = most_lexer_numbers;
  }
  return sizes;
}

/// What is needed only while the tables are made.
template <const automaton_sizes &Sizes> struct automaton_memory {
  static constexpr auto many(int count) noexcept {
    return static_cast<std::size_t>(count);
  }

  int number[2 * many(Sizes.grammar_symbols)]{};
  int first_production[many(Sizes.symbols) + 1]{};
  lr_production productions[many(Sizes.productions)]{};
  lr_symbol symbols[many(Sizes.items)]{};
  lr_symbol row[many(Sizes.items)]{};
  lr_gap row_gaps[many(Sizes.items)]{};
  lr_gap rule_gaps[many(Sizes.items)]{};
  lr_place rule_places[many(Sizes.items)]{};
  lr_choice choices[many(Sizes.items)]{};

  int first_item[many(Sizes.states) + 1]{};
  int older_state[many(Sizes.states) + 1]{};
  int items[2 * many(Sizes.items)]{};
  int first_edge[many(Sizes.states) + 1]{};
  int first_end[many(Sizes.states) + 1]{};
  lr_edge edges[many(Sizes.edges)]{};
  lr_end ends[many(Sizes.edges)]{};
  int all[many(Sizes.items)]{};
  int next_in_chain[many(Sizes.items)]{};
  int first_in_chain[many(Sizes.symbols)]{};
  int last_in_chain[many(Sizes.symbols)]{};
  int seen_symbol[many(Sizes.symbols)]{};
  int expected[many(Sizes.symbols)]{};
  bool can_be_empty[many(Sizes.symbols)]{};
  int marks[many(Sizes.symbols)]{};
  int first_tail[many(Sizes.productions)]{};
  bool is_asked[many(Sizes.productions)]{};
  std::uint64_t sets[many(Sizes.set_words)]{};
  int first_link[3 * many(Sizes.edges)]{};
  lr_link links[many(Sizes.links)]{};
  int depth[3 * many(Sizes.edges)]{};
  int asks[3 * many(Sizes.edges)]{};
  int pending[3 * many(Sizes.edges)]{};

  int first_member[many(Sizes.lexer_states) + 1]{};
  int older_row[many(Sizes.lexer_states) + 1]{};
  int members[many(Sizes.members)]{};
  class_set run_sets[most_lexer_runs]{};
  int place_of[many(Sizes.parts)]{};
  int list_of[2 * many(Sizes.parts)]{};
  lex_edge lexer_edges[many(Sizes.lexer_edges)]{};
  std::uint32_t cell_to[many(Sizes.lexer_states)]{};
  int edge_of[many(Sizes.states * (Sizes.symbols + 1))]{};
  std::uint64_t wanted[many(Sizes.symbols) / 64 + 1]{};
  int seen_part[many(Sizes.parts)]{};
  int waiting[4 * many(Sizes.parts)]{};
  lex_place places[many(Sizes.places)]{};
  int last_row[many(Sizes.places)]{};
  int first_way[many(Sizes.ways)]{};
  lex_way ways[many(Sizes.ways)]{};
  int first_list[many(Sizes.grammar_symbols)]{};

  constexpr lr_rules_room for_rules(int *terminals) noexcept {
    return {number,      terminals,         first_production,
            productions, rule_gaps,         symbols,
            row,         row_gaps,          rule_places,
            choices,     Sizes.productions, Sizes.items};
  }
  constexpr lalr_room for_parser() noexcept {
    return {{first_item, older_state, items, Sizes.states, 2 * Sizes.items},
            first_edge,
            first_end,
            edges,
            ends,
            all,
            next_in_chain,
            first_in_chain,
            last_in_chain,
            seen_symbol,
            expected,
            can_be_empty,
            marks,
            first_tail,
            is_asked,
            sets,
            first_link,
            links,
            depth,
            asks,
            pending,
            edge_of,
            Sizes.edges,
            Sizes.links};
  }
  constexpr dfa_room for_lexer(std::uint32_t *rows, byte_run *runs) noexcept {
    return {
        {first_member, older_row, members, Sizes.lexer_states, Sizes.members},
        rows,
        runs,
        run_sets,
        lexer_edges,
        cell_to,
        place_of,
        list_of,
        seen_part,
        waiting,
        places,
        last_row,
        first_way,
        ways,
        first_list,
        Sizes.lexer_numbers,
        most_lexer_runs,
        Sizes.lexer_edges,
        Sizes.places,
        Sizes.ways - 1};
  }
};

/// The tables, with room for one element more than Counts says, because no
/// array can be empty.
template <const automaton_counts &Counts> struct automaton_tables {
  static constexpr auto many(int count) noexcept {
    return static_cast<std::size_t>(count) + 1;
  }

  automaton_problem problem = automaton_problem::overflow;
  automaton_counts counts{};
  std::uint32_t lexer[many(Counts.lexer_count)]{};
  parser_cell parser[many(Counts.parser_count)]{};
  byte_run runs[many(Counts.run_count)]{};
  reduction reductions[many(Counts.reduction_count)]{};
  int first_gap[many(Counts.reduction_count)]{};
  lr_gap gaps[many(Counts.gap_count)]{};
  int terminals[many(Counts.symbol_count)]{};
  unsigned char column_of[256]{};
  wide_classes wide{};

  constexpr automaton_view view() const noexcept {
    return {lexer,
            counts.lexer_width,
            counts.first_row,
            column_of,
            runs,
            &wide,
            parser,
            counts.parser_width,
            counts.end_of_text,
            reductions,
            first_gap,
            gaps,
            terminals};
  }
};

/// As much room as the tables can need with memory of some sizes.
constexpr automaton_counts most_of(const automaton_sizes &sizes) noexcept {
  automaton_counts most{};
  most.lexer_count = sizes.lexer_numbers;
  most.parser_count = sizes.states * (sizes.symbols + 1);
  most.run_count = most_lexer_runs;
  most.reduction_count = sizes.productions;
  most.gap_count = sizes.items;
  most.symbol_count = sizes.symbols;
  return most;
}

template <const automaton_sizes &Sizes, typename Tables>
constexpr automaton_room room_of(automaton_memory<Sizes> &memory,
                                 Tables &made) noexcept {
  return {memory.for_rules(made.terminals),
          memory.for_parser(),
          memory.for_lexer(made.lexer, made.runs),
          made.parser,
          made.reductions,
          made.first_gap,
          made.gaps,
          made.column_of,
          memory.wanted,
          Sizes.states * (Sizes.symbols + 1)};
}

/// Makes the tables of a grammar in memory that somebody else has.
template <const automaton_sizes &Sizes, typename Tables>
constexpr void make_tables(automaton_memory<Sizes> &memory, Tables &all,
                           const grammar_view &g, int start) noexcept {
  automaton_maker maker{room_of(memory, all), g};
  maker.make(start);
  all.problem = maker.problem;
  if (all.problem == automaton_problem::nothing) {
    all.counts = maker.counts();
    all.wide = maker.lexer.classes.wide;
  }
}

/// The sizes for a grammar with memory of some level.
template <typename Grammar, int Level> struct automaton_level {
  static constexpr automaton_sizes sizes = sizes_of(Grammar::view, Level);
  static constexpr automaton_counts most = most_of(sizes);
};

/// Makes the tables while compiling, with little memory. Who needs more has to
/// do it in a program.
template <typename Grammar, int Start> struct automaton_attempt {
  using level = automaton_level<Grammar, 0>;
  static constexpr auto make() noexcept {
    const auto tables = Grammar::tables; // GCC 9 would copy it for each element
    automaton_memory<level::sizes> memory{};
    automaton_tables<level::most> all{};
    make_tables(memory, all, tables.view(), Start);
    return all;
  }
  static constexpr auto made = make();
};

/// The tables of a constant without the room that they don't use.
template <const auto &Made, const automaton_counts &Counts>
constexpr auto exact_automaton() noexcept {
  const auto from = Made;
  automaton_tables<Counts> to{};
  to.problem = from.problem;
  to.counts = from.counts;
  copy_all(from.lexer, Counts.lexer_count, to.lexer);
  copy_all(from.parser, Counts.parser_count, to.parser);
  copy_all(from.runs, Counts.run_count, to.runs);
  copy_all(from.reductions, Counts.reduction_count, to.reductions);
  copy_all(from.first_gap, Counts.reduction_count, to.first_gap);
  copy_all(from.gaps, Counts.gap_count, to.gaps);
  copy_all(from.terminals, Counts.symbol_count, to.terminals);
  copy_all(from.column_of, 256, to.column_of);
  to.wide = from.wide;
  return to;
}

/// The tables of a grammar for one of its rules.
template <typename Grammar, int Start> struct automaton_def {
  using attempt = automaton_attempt<Grammar, Start>;
  static constexpr automaton_problem problem = attempt::made.problem;
  static constexpr automaton_counts counts = attempt::made.counts;
  static constexpr auto tables = exact_automaton<attempt::made, counts>();
  static constexpr automaton_view view = tables.view();
};

} // namespace ctparsing::detail
CTPARSING_RUN_ONCE_END

#endif
