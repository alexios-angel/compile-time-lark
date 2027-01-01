#ifndef CTPARSING__SHIFT_REDUCE__HPP
#define CTPARSING__SHIFT_REDUCE__HPP

#include "automaton.hpp"
#include "parse_memory.hpp"
#include "tree_builder.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#include <string_view>
#endif

// The fast parser. It goes from state to state by the tables of an automaton
// (automaton.hpp), and makes the tree on its way.
//
// On a stack, it has the symbols that it has read. When all symbols of a
// production lie on top, the rule takes their place. What they leave in the
// tree waits beside the stack, until a tree takes it in. So the nodes come out
// in the same order as from tree_builder.hpp, and their trees are the same.
//
// It gives up where the text is wrong. Earley's parser says then what could
// have come there.
//
// All that it needs for a token is in the variables of one function, and nobody
// else has a pointer to them. That lets the compiler keep them in registers. So
// what is rarely needed stands in functions of their own, which get copies.

#if defined(__GNUC__)
#define CTPARSING_RARE __attribute__((noinline, cold))
#elif defined(_MSC_VER)
#define CTPARSING_RARE __declspec(noinline)
#else
#define CTPARSING_RARE
#endif

namespace ctparsing::detail {

/// A symbol on the stack.
struct stacked {
  int row;   ///< the state of the parser behind it
  int begin; ///< where it begins in the text
  int first; ///< the first node that it leaves
};

/// How many elements of each kind.
struct stack_counts {
  int stacked;
  int kids;
  int nodes;
};

/// The memory of the fast parser.
struct stack_room {
  stacked *stack;
  stored_node *kids; ///< the nodes that don't have a parent yet
  stored_node *nodes;
  stack_counts most;
};

/// Memory that stays as it is. Others give more when they are asked.
struct fixed_room : stack_room {
  constexpr stack_room grow(stack_counts /*used*/,
                            stack_counts /*more*/) const noexcept {
    return *this;
  }
};

/// Finds tokens with the states of an automaton.
struct token_finder {
  automaton_view a;
  const automaton_view *tables; ///< the same for other functions
  const grammar_view *g;
  const char *text;
  const char *end;
  const char *here;  ///< behind the token
  const char *begin; ///< of the token

  constexpr token_finder(const automaton_view &automaton,
                         const grammar_view &grammar,
                         std::string_view of) noexcept
      : a{automaton}, tables{&automaton}, g{&grammar}, text{of.data()},
        end{text + of.size()}, here{text}, begin{text} {}

  /// Finds what matches at this place, and goes behind it. Gives the number in
  /// the first column of its row, or 0.
  CTLL_FORCE_INLINE constexpr int match(int first_row) noexcept {
    begin = here;
    std::uint32_t row = static_cast<std::uint32_t>(first_row);
    while (here != end) {
      const std::uint32_t cell = take_one(row);
      if (cell == 0) {
        break;
      }
      row = cell & cell_row;
      if (cell < cell_run) {
        continue;
      }
      if (cell >= cell_last) {
        return static_cast<int>(row);
      }
      if (!is_constant_evaluated() && take_run(cell)) {
        break;
      }
    }
    const int found = static_cast<int>(a.lexer[row]);
    return found != 0 ? found : match_again(first_row);
  }

private:
  /// A character beyond ASCII.
  struct wide_step {
    int size; ///< 0 if nothing fits
    std::uint32_t cell;
  };
  struct shorter_match {
    int number;
    const char *end;
  };

  CTLL_FORCE_INLINE constexpr std::uint32_t
  column_of(char letter) const noexcept {
    return a.column_of[static_cast<unsigned char>(letter)];
  }

  /// Goes over a character, and gives what the table says about it. If nothing
  /// fits, that is 0, and this stays where it is.
  CTLL_FORCE_INLINE constexpr std::uint32_t
  take_one(std::uint32_t row) noexcept {
    const std::uint32_t cell = a.lexer[row + column_of(*here)];
    if (cell > static_cast<std::uint32_t>(a.lexer_width)) {
      ++here;
      return cell;
    }
    if (cell == 0) {
      return 0;
    }
    const wide_step step = take_wide(*tables, *g, row, here, end);
    here += step.size;
    return step.cell;
  }

  /// Goes over the run that begins here. Says whether the match ends with it.
  CTLL_FORCE_INLINE bool take_run(std::uint32_t cell) noexcept {
    const run_end stop =
        go_over(a.runs[(cell & cell_runs) / cell_run - 1], here, end);
    here = stop.here;
    return stop.is_known && (cell & cell_closed) != 0;
  }

  CTPARSING_RARE static constexpr wide_step
  take_wide(const automaton_view &a, const grammar_view &g, std::uint32_t row,
            const char *here, const char *end) noexcept {
    const std::string_view rest{here, static_cast<std::size_t>(end - here)};
    const character one = read_character(rest, 0);
    const std::uint32_t cell =
        a.lexer[row +
                static_cast<std::uint32_t>(automaton_view::first_class +
                                           a.wide->class_of(g, one.code))];
    return {cell == 0 ? 0 : one.size, cell};
  }

  /// Something has begun to match and then did not. This goes the same way
  /// again, to the last place where a terminal had matched.
  CTPARSING_RARE static constexpr shorter_match
  find_shorter(const automaton_view &a, const grammar_view &g, int first_row,
               const char *begin, const char *stop) noexcept {
    shorter_match last{0, begin};
    std::uint32_t row = static_cast<std::uint32_t>(first_row);
    for (const char *here = begin; here != stop;) {
      wide_step step{
          1, a.lexer[row + a.column_of[static_cast<unsigned char>(*here)]]};
      if (step.cell == static_cast<std::uint32_t>(a.lexer_width)) {
        step = take_wide(a, g, row, here, stop);
      }
      here += step.size;
      row = step.cell & cell_row;
      if (a.lexer[row] != 0) {
        last = {static_cast<int>(a.lexer[row]), here};
      }
    }
    return last;
  }
  CTLL_FORCE_INLINE constexpr int match_again(int first_row) noexcept {
    const shorter_match found =
        find_shorter(*tables, *g, first_row, begin, here);
    here = found.end;
    return found.number;
  }
};

template <typename Room> struct shift_reduce : token_finder {
  Room *room;
  stack_room memory;
  stack_counts used{0, 0, 0};
  int row = 0;        ///< the state of the parser
  int then = 0;       ///< what comes next, as in parser_cell
  int last_end = 0;   ///< where the last token ends that has been read
  int next_begin = 0; ///< and where the next one begins
  int last_production = 0;
  bool gave_up = false; ///< because there is no more memory

  constexpr shift_reduce(const automaton_view &automaton,
                         const grammar_view &grammar, std::string_view of,
                         Room &with) noexcept
      : token_finder{automaton, grammar, of}, room{&with}, memory{with} {}

  /// Reads the text and makes its tree. Gives false if it can't.
  CTLL_FORCE_INLINE constexpr bool run() {
    int symbol = 0; ///< of a token that has been found, but not read yet
    push({0, 0, 0});
    then = a.parser[0].then >> wrap_bits;
    while (!gave_up) {
      if (then < 0) {
        reduce(~then);
        continue;
      }
      symbol = symbol != 0 ? symbol : find_token();
      const parser_cell cell = a.parser[row + symbol];
      if (cell.to > 0) {
        shift(symbol, cell);
        symbol = 0;
      } else if (cell.to < ~0) {
        then = cell.to;
      } else {
        return cell.to != 0 && finish();
      }
    }
    return false;
  }

private:
  /// Finds the next token that the parser can use, and gives its symbol. At the
  /// end of the text, that is the end. Gives 0 if nothing fits.
  CTLL_FORCE_INLINE constexpr int find_token() noexcept {
    int found = 0;
    do {
      if (here == end) {
        next_begin = static_cast<int>(here - text);
        return a.end_of_text;
      }
      found = match(then);
    } while (found % 2 != 0 && a.parser[row + found / 2].to == 0);
    next_begin = static_cast<int>(begin - text);
    return found / 2;
  }

  CTLL_FORCE_INLINE constexpr void get_room(stack_counts more) {
    memory = room->grow(used, more);
    gave_up = memory.most.stacked - used.stacked < more.stacked ||
              memory.most.kids - used.kids < more.kids ||
              memory.most.nodes - used.nodes < more.nodes;
  }

  CTLL_FORCE_INLINE constexpr void push(const stacked &one) {
    if (used.stacked == memory.most.stacked) {
      get_room({1, 0, 0});
      if (gave_up) {
        return;
      }
    }
    memory.stack[used.stacked++] = one;
  }

  /// Reads a token. A rule that has nothing else makes its tree at once.
  CTLL_FORCE_INLINE constexpr void shift(int symbol, parser_cell cell) {
    row = cell.to >> 1;
    then = cell.then >> wrap_bits;
    push({row, next_begin, used.kids});
    last_end = static_cast<int>(here - text);
    if (cell.to % 2 != 0) {
      add_kid({a.terminals[symbol], next_begin, last_end, 0, 0, none});
    }
    if ((cell.then & wrap_mask) != 0) {
      last_production = a.reductions[cell.then & wrap_mask].production;
      add_tree(next_begin, used.kids - cell.to % 2);
    }
  }

  /// A rule takes the place of its symbols.
  CTLL_FORCE_INLINE constexpr void reduce(int number) {
    const reduction one = a.reductions[number];
    if (one.length == 0) {
      push({0, next_begin, used.kids});
    } else {
      used.stacked -= one.length - 1;
    }
    if (one.gap_count != 0) {
      fill_gaps(a.first_gap[number], one);
    }
    if (gave_up) {
      return;
    }
    stacked &self = memory.stack[used.stacked - 1];
    last_production = one.production;
    if (one.what == leaves::tree ||
        (one.what == leaves::one && used.kids - self.first != 1)) {
      add_tree(self.begin, self.first);
    }
    const parser_cell cell =
        a.parser[memory.stack[used.stacked - 2].row + one.rule];
    row = cell.to >> 1;
    then = cell.then >> wrap_bits;
    self.row = row;
  }

  // The tree

  CTLL_FORCE_INLINE constexpr void add_kid(const stored_node &kid) {
    if (used.kids == memory.most.kids) {
      get_room({0, 1, 0});
      if (gave_up) {
        return;
      }
    }
    memory.kids[used.kids++] = kid;
  }

  /// The nodes from `first` on become the children of a tree from the last
  /// production.
  CTLL_FORCE_INLINE constexpr void add_tree(int from, int first) {
    const int count = used.kids - first;
    const int first_node = used.nodes;
    // One more is for the root.
    if (memory.most.nodes - used.nodes <= count) {
      get_room({0, 0, count + 1});
      if (gave_up) {
        return;
      }
    }
    for (int i = first; i < used.kids; ++i) {
      place(memory.kids[i]);
    }
    used.kids = first;
    add_kid({~last_production, from, from < last_end ? last_end : from,
             first_node, count, none});
  }

  /// Gives a node its place, which is what its children need to know.
  CTLL_FORCE_INLINE constexpr void place(const stored_node &kid) noexcept {
    for (int i = 0; i < kid.count; ++i) {
      memory.nodes[kid.first + i].parent = used.nodes;
    }
    memory.nodes[used.nodes++] = kid;
  }

  /// Puts a None wherever an optional part isn't there, and takes out the
  /// tokens that only other productions want.
  CTLL_FORCE_INLINE constexpr void fill_gaps(int first_gap,
                                             const reduction &one) {
    for (int i = one.gap_count - 1; i >= 0 && !gave_up; --i) {
      const lr_gap gap = a.gaps[first_gap + i];
      const stacked next = gap.at == one.length
                               ? stacked{0, next_begin, used.kids}
                               : memory.stack[used.stacked - 1 + gap.at];
      if (memory.most.kids - used.kids < gap.nones) {
        get_room({0, gap.nones, 0});
      }
      if (!gave_up) {
        fill_gap(memory.kids, used.kids, next, gap.nones);
        used.kids += gap.nones;
      }
    }
  }
  /// Puts some None in front of the nodes that a symbol leaves. If that is less
  /// than none, it takes the token out.
  CTPARSING_RARE static constexpr void
  fill_gap(stored_node *kids, int count, stacked symbol, int nones) noexcept {
    for (int i = symbol.first + 1; nones < 0 && i < count; ++i) {
      kids[i - 1] = kids[i];
    }
    for (int i = count - 1; nones > 0 && i >= symbol.first; --i) {
      kids[i + nones] = kids[i];
    }
    for (int i = 0; i < nones; ++i) {
      kids[symbol.first + i] = {no_part, symbol.begin, symbol.begin, 0,
                                0,       none};
    }
  }

  /// A start rule that left its children, or none at all, is a tree as well.
  CTLL_FORCE_INLINE constexpr bool finish() {
    if (used.kids != 1) {
      add_tree(memory.stack[1].begin, 0);
    }
    if (!gave_up) {
      place(memory.kids[0]);
    }
    return !gave_up;
  }
};

/// Reads a text and makes its tree in some memory. Gives the number of nodes: 0
/// if the text is wrong, and none if the memory isn't enough.
template <typename Room>
constexpr int read_fast(const automaton_view &a, const grammar_view &g,
                        std::string_view text, Room &room) {
  shift_reduce<Room> parser{a, g, text, room};
  const bool is_right = parser.run();
  return is_right ? parser.used.nodes : parser.gave_up ? none : 0;
}

} // namespace ctparsing::detail

#endif
