#ifndef CTPARSING__LATE_AUTOMATON__HPP
#define CTPARSING__LATE_AUTOMATON__HPP

#include "automaton_memory.hpp"
#include "heap_array.hpp"
#include "run_once.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#endif

// Where a program gets the tables of the fast parser from (automaton.hpp).
//
// For a small grammar, the compiler makes them. With a large one it would take
// long, and compilers give up after a number of steps. So there the program
// makes them itself when it first reads a text, with the same code.

namespace ctparsing::detail {

/// How large a grammar can be for the compiler: the symbols in its productions,
/// and the places in its regexes. Each of them takes about 600 steps, and a few
/// times as many if the grammar has many rules. Compilers give up after a
/// million.
inline constexpr int most_compiled = 300;

/// Whether the program has to make the tables.
template <typename Grammar, int Start> constexpr bool is_late() noexcept {
  if constexpr (Grammar::view.rhs_count + places_of(Grammar::view) >
                most_compiled) {
    return true;
  } else {
    return automaton_def<Grammar, Start>::problem ==
           automaton_problem::overflow;
  }
}

CTPARSING_RUN_ONCE_BEGIN
/// The tables of a grammar on the heap.
class heap_automaton {
public:
  template <typename Tables>
  explicit heap_automaton(const Tables &made)
      : lexer_(made.lexer, many(made.counts.lexer_count)),
        parser_(made.parser, many(made.counts.parser_count)),
        runs_(made.runs, many(made.counts.run_count)),
        reductions_(made.reductions, many(made.counts.reduction_count)),
        first_gap_(made.first_gap, many(made.counts.reduction_count)),
        gaps_(made.gaps, many(made.counts.gap_count)),
        terminals_(made.terminals, many(made.counts.symbol_count)),
        column_of_(made.column_of, 256), wide_(made.wide),
        view{lexer_.data(),
             made.counts.lexer_width,
             made.counts.first_row,
             column_of_.data(),
             runs_.data(),
             &wide_,
             parser_.data(),
             made.counts.parser_width,
             made.counts.end_of_text,
             reductions_.data(),
             first_gap_.data(),
             gaps_.data(),
             terminals_.data()} {}
  heap_automaton(const heap_automaton &) = delete;
  heap_automaton &operator=(const heap_automaton &) = delete;

private:
  static constexpr std::size_t many(int count) noexcept {
    return static_cast<std::size_t>(count);
  }

  heap_array<std::uint32_t> lexer_;
  heap_array<parser_cell> parser_;
  heap_array<byte_run> runs_;
  heap_array<reduction> reductions_;
  heap_array<int> first_gap_;
  heap_array<lr_gap> gaps_;
  heap_array<int> terminals_;
  heap_array<unsigned char> column_of_;
  wide_classes wide_;

public:
  automaton_view view; ///< comes last, because it points to all the others
};

/// Makes the tables with more and more memory, until that is enough. Nobody
/// deletes them, so they are still there when a program ends and its last
/// objects read a text. Gives nullptr if the grammar needs the other parser.
template <typename Grammar, int Start, int Level = 0>
const automaton_view *make_late_tables() {
  using level = automaton_level<Grammar, Level>;
  heap_array<automaton_memory<level::sizes>> memory(1);
  heap_array<automaton_tables<level::most>> made(1);
  make_tables(*memory.data(), *made.data(), Grammar::view, Start);
  if (made.data()->problem == automaton_problem::nothing) {
    return &(new heap_automaton(*made.data()))->view;
  }
  if constexpr (Level < last_automaton_level) {
    if (made.data()->problem == automaton_problem::overflow) {
      return make_late_tables<Grammar, Start, Level + 1>();
    }
  }
  return nullptr;
}
CTPARSING_RUN_ONCE_END

/// The tables of a grammar for its usual start rule, or nullptr.
template <typename Grammar, int Start> const automaton_view *find_tables() {
  if constexpr (Start == none) {
    return nullptr;
  } else if constexpr (is_late<Grammar, Start>()) {
    static const automaton_view *const made =
        make_late_tables<Grammar, Start>();
    return made;
  } else if constexpr (automaton_def<Grammar, Start>::problem ==
                       automaton_problem::nothing) {
    return &automaton_def<Grammar, Start>::view;
  } else {
    return nullptr;
  }
}

} // namespace ctparsing::detail

#endif
