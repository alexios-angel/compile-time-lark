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
// else has a pointer to them. That lets the compiler keep them in registers. A
// processor has few of those, so there are no more variables than needed, and
// what is rarely needed stands in functions of their own, which get copies.

#ifdef __GNUC__
#define CTPARSING_RARE __attribute__((noinline, cold))
#else
#define CTPARSING_RARE CTPARSING_NOINLINE
#endif

namespace ctparsing::detail {

/// Gives a value that a compiler knows nothing about, and only where the
/// program comes by. In one way of a branch, that keeps the branch from
/// becoming a calculation. A processor guesses a branch and goes on at once,
/// but for a calculation it waits until all that goes into it is there. In a
/// loop where each step needs the last one, the waiting takes longer than the
/// work.
template <typename T> CTPARSING_ALWAYS_INLINE T guess(T value) noexcept {
#ifdef __GNUC__
  __asm__ volatile("" : "+r"(value));
#endif
  return value;
}

/// A symbol on the stack.
struct stacked {
  int row;            ///< the state of the parser behind it
  int begin;          ///< where it begins in the text
  stored_node *first; ///< the first node that it leaves
};

/// How many elements of each kind.
struct stack_counts {
  int stacked;
  int kids;
  int nodes;
};

/// The memory of the fast parser. The stack has room for one symbol at least.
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

  constexpr token_finder(const automaton_view &its_tables,
                         const grammar_view &its_grammar,
                         std::string_view of) noexcept
      : a{its_tables}, tables{&its_tables}, g{&its_grammar}, text{of.data()},
        end{text + of.size()}, here{text}, begin{text} {}

  /// Finds what matches at this place, and goes behind it. Gives the number in
  /// the first column of its row, or 0.
  CTPARSING_ALWAYS_INLINE constexpr int match(int first_row) noexcept {
    begin = here;
    std::uint32_t row = static_cast<std::uint32_t>(first_row);
    while (here != end) {
      step one{1,
               a.lexer[row + a.column_of[static_cast<unsigned char>(*here)]]};
      if (one.cell <= cell_wide) {
        one = one.cell == 0 ? one : take_wide(*tables, *g, row, here, end);
      }
      if (one.cell == 0) {
        break;
      }
      here += one.size;
      row = one.cell & cell_row;
      if (one.cell >= cell_last) {
        return static_cast<int>(row);
      }
      if (one.cell >= cell_run && !is_constant_evaluated() &&
          take_run(one.cell)) {
        break;
      }
    }
    const int found = static_cast<int>(a.lexer[row]);
    return found != 0 ? found : match_again(first_row);
  }

private:
  /// A character, and what the table says about it.
  struct step {
    int size;
    std::uint32_t cell;
  };
  struct shorter_match {
    int number;
    const char *end;
  };

  /// Goes over the run that begins here. Says whether the match ends with it.
  CTPARSING_ALWAYS_INLINE bool take_run(std::uint32_t cell) noexcept {
    const run_end stop =
        go_over(*find_run((cell & cell_runs) / cell_run), here, end);
    here = stop.here;
    return stop.is_known && (cell & cell_closed) != 0;
  }
  CTPARSING_ALWAYS_INLINE const byte_run *
  find_run(std::uint32_t number) noexcept {
    switch (number) {
    case 1:
      return guess(a.runs);
    case 2:
      return guess(a.runs + 1);
    case 3:
      return guess(a.runs + 2);
    case 4:
      return guess(a.runs + 3);
    default:
      return a.runs + (number - 1);
    }
  }

  /// Looks at a character beyond ASCII.
  CTPARSING_RARE static constexpr step
  take_wide(const automaton_view &a, const grammar_view &g, std::uint32_t row,
            const char *here, const char *end) noexcept {
    const std::string_view rest{here, static_cast<std::size_t>(end - here)};
    const character one = read_character(rest, 0);
    const std::uint32_t cell =
        a.lexer[row +
                static_cast<std::uint32_t>(automaton_view::first_class +
                                           a.wide->class_of(g, one.code))];
    return {one.size, cell};
  }

  /// Something has begun to match and then did not. This goes the same way
  /// again, to the last place where a terminal had matched.
  CTPARSING_RARE static constexpr shorter_match
  find_shorter(const automaton_view &a, const grammar_view &g, int first_row,
               const char *begin, const char *stop) noexcept {
    shorter_match last{0, begin};
    std::uint32_t row = static_cast<std::uint32_t>(first_row);
    for (const char *here = begin; here != stop;) {
      step one{1,
               a.lexer[row + a.column_of[static_cast<unsigned char>(*here)]]};
      if (one.cell == cell_wide) {
        one = take_wide(a, g, row, here, stop);
      }
      here += one.size;
      row = one.cell & cell_row;
      if (a.lexer[row] != 0) {
        last = {static_cast<int>(a.lexer[row]), here};
      }
    }
    return last;
  }
  CTPARSING_ALWAYS_INLINE constexpr int match_again(int first_row) noexcept {
    const shorter_match found =
        find_shorter(*tables, *g, first_row, begin, here);
    here = found.end;
    return found.number;
  }
};

template <typename Room> struct shift_reduce : token_finder {
  Room *room;
  stack_room memory;
  stacked *last;         ///< where the last symbol can be
  stored_node *kids_end; ///< behind the last place for one of them
  stacked *top;          ///< the last symbol
  stored_node *kid;      ///< behind the last node that has no parent yet
  int node_count = 0;
  int row = 0;      ///< the state of the parser
  int then = 0;     ///< what comes next, as in parser_cell
  int last_end = 0; ///< where the last token ends that has been read
  int last_production = 0;
  bool gave_up = false; ///< because there is no more memory

  constexpr shift_reduce(const automaton_view &its_tables,
                         const grammar_view &its_grammar, std::string_view of,
                         Room &with) noexcept
      : token_finder{its_tables, its_grammar, of}, room{&with}, memory{with},
        last{with.stack + with.most.stacked - 1},
        kids_end{with.kids + with.most.kids}, top{with.stack}, kid{with.kids} {}

  /// Reads the text and makes its tree. Gives false if it can't.
  CTPARSING_ALWAYS_INLINE constexpr bool run() {
    int symbol = 0; ///< of a token that has been found, but not read yet
    *top = {0, 0, kid};
    then = a.parser[0].then >> wrap_bits;
    while (then >= 0 || reduce(~then)) {
      if (then < 0) {
        continue;
      }
      symbol = symbol != 0 ? symbol : find_token();
      const parser_cell cell = a.parser[row + symbol];
      if (cell.to > 0 && !shift(symbol, cell)) {
        return false;
      }
      if (cell.to > 0) {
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
  CTPARSING_ALWAYS_INLINE constexpr int
  place_of(const char *where) const noexcept {
    return static_cast<int>(where - text);
  }

  /// Finds the next token that the parser can use, and gives its symbol. At the
  /// end of the text, that is the end. Gives 0 if nothing fits.
  CTPARSING_ALWAYS_INLINE constexpr int find_token() noexcept {
    int found = 0;
    do {
      if (here == end) {
        begin = here;
        return a.end_of_text;
      }
      found = match(first_row());
    } while (found % 2 != 0 && a.parser[row + found / 2].to == 0);
    return found / 2;
  }

  /// The row with which the lexer begins. Often that is the same one in all
  /// states of the parser.
  CTPARSING_ALWAYS_INLINE constexpr int first_row() const noexcept {
    if (a.first_row == none) {
      return then;
    }
    return is_constant_evaluated() ? a.first_row : guess(a.first_row);
  }

  /// Gets more memory. Gives false if there isn't any.
  CTPARSING_ALWAYS_INLINE constexpr bool get_room(stack_counts more) {
    const stack_counts used{static_cast<int>(top - memory.stack) + 1,
                            static_cast<int>(kid - memory.kids), node_count};
    memory = room->grow(used, more);
    last = memory.stack + memory.most.stacked - 1;
    kids_end = memory.kids + memory.most.kids;
    top = memory.stack + used.stacked - 1;
    kid = memory.kids + used.kids;
    gave_up = last - top < more.stacked || kids_end - kid < more.kids ||
              memory.most.nodes - node_count < more.nodes;
    return !gave_up;
  }

  /// Reads a token. A rule that has nothing else makes its tree at once.
  CTPARSING_ALWAYS_INLINE constexpr bool shift(int symbol, parser_cell cell) {
    if ((top == last || kid == kids_end ||
         memory.most.nodes - node_count < 2) &&
        !get_room({1, 1, 2})) {
      return false;
    }
    const int from = place_of(begin);
    const int kept = cell.to % 2;
    const int wrap = cell.then & wrap_mask;
    row = cell.to >> 1;
    then = cell.then >> wrap_bits;
    last_end = place_of(here);
    *++top = {row, from, kid};
    if (wrap != 0) {
      if (kept != 0) {
        memory.nodes[node_count] = token(symbol, from);
      }
      *kid++ = {~a.reductions[wrap].production,
                from,
                last_end,
                node_count,
                kept,
                none};
      node_count += kept;
    } else if (kept != 0) {
      *kid++ = token(symbol, from);
    }
    return true;
  }
  CTPARSING_ALWAYS_INLINE constexpr stored_node token(int symbol,
                                                      int from) const noexcept {
    return {a.terminals[symbol], from, last_end, 0, 0, none};
  }

  /// A rule takes the place of its symbols.
  CTPARSING_ALWAYS_INLINE constexpr bool reduce(int number) {
    const reduction one = a.reductions[number];
    if (one.length == 0) {
      if (top == last && !get_room({1, 0, 0})) {
        return false;
      }
      *++top = {0, place_of(begin), kid};
    } else {
      take_symbols(one.length - 1);
    }
    if (one.gap_count != 0 && !fill_gaps(a.first_gap[number], one)) {
      return false;
    }
    last_production = one.production;
    if ((one.what == leaves::tree ||
         (one.what == leaves::one && kid - top->first != 1)) &&
        !add_tree()) {
      return false;
    }
    const parser_cell cell = a.parser[(top - 1)->row + one.rule];
    row = cell.to >> 1;
    then = cell.then >> wrap_bits;
    top->row = row;
    return true;
  }

  /// Takes symbols from the stack. Most rules are short.
  CTPARSING_ALWAYS_INLINE constexpr void take_symbols(int count) noexcept {
    if (is_constant_evaluated() || count > 2) {
      top -= count;
    } else if (count == 2) {
      top = guess(top - 2);
    } else if (count == 1) {
      top = guess(top - 1);
    }
  }

  // The tree

  /// The nodes of the last symbol become the children of a tree from the last
  /// production.
  CTPARSING_ALWAYS_INLINE constexpr bool add_tree() {
    const auto count = static_cast<int>(kid - top->first);
    // One more is for the root.
    if ((memory.most.nodes - node_count <= count || kid == kids_end) &&
        !get_room({0, 1, count + 1})) {
      return false;
    }
    const int first_node = node_count;
    for (const stored_node *one = top->first; one != kid; ++one) {
      place(*one);
    }
    const int from = top->begin;
    kid = top->first;
    *kid++ = {~last_production, from,  from < last_end ? last_end : from,
              first_node,       count, none};
    return true;
  }

  /// Gives a node its place, which is what its children need to know.
  CTPARSING_ALWAYS_INLINE constexpr void
  place(const stored_node &one) noexcept {
    for (int i = 0; i < one.count; ++i) {
      memory.nodes[one.first + i].parent = node_count;
    }
    memory.nodes[node_count++] = one;
  }

  /// Puts a None wherever an optional part isn't there, and takes out the
  /// tokens that only other productions want.
  CTPARSING_ALWAYS_INLINE constexpr bool fill_gaps(int first_gap,
                                                   const reduction &one) {
    for (int i = one.gap_count - 1; i >= 0; --i) {
      const lr_gap gap = a.gaps[first_gap + i];
      if (kids_end - kid < gap.nones && !get_room({0, gap.nones, 0})) {
        return false;
      }
      const stacked next =
          gap.at == one.length ? stacked{0, place_of(begin), kid} : top[gap.at];
      fill_gap(next, kid, gap.nones);
      kid += gap.nones;
    }
    return true;
  }
  /// Puts some None in front of the nodes that a symbol leaves. If that is less
  /// than none, it takes the token out.
  CTPARSING_RARE static constexpr void
  fill_gap(stacked symbol, stored_node *kid, int nones) noexcept {
    for (stored_node *to = symbol.first; nones < 0 && to + 1 != kid; ++to) {
      *to = *(to + 1);
    }
    for (stored_node *from = kid; nones > 0 && from != symbol.first;) {
      --from;
      *(from + nones) = *from;
    }
    for (int i = 0; i < nones; ++i) {
      symbol.first[i] = {no_part, symbol.begin, symbol.begin, 0, 0, none};
    }
  }

  /// A start rule that left its children, or none at all, is a tree as well.
  CTPARSING_ALWAYS_INLINE constexpr bool finish() {
    if (kid - top->first != 1 && !add_tree()) {
      return false;
    }
    place(memory.kids[0]);
    return true;
  }
};

/// Reads a text and makes its tree in some memory. Gives the number of nodes: 0
/// if the text is wrong, and none if the memory isn't enough.
template <typename Room>
constexpr int read_fast(const automaton_view &a, const grammar_view &g,
                        std::string_view text, Room &room) {
  shift_reduce<Room> parser{a, g, text, room};
  const bool is_right = parser.run();
  return is_right ? parser.node_count : parser.gave_up ? none : 0;
}

} // namespace ctparsing::detail

#endif
