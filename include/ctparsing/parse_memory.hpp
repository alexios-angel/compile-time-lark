#ifndef CTPARSING__PARSE_MEMORY__HPP
#define CTPARSING__PARSE_MEMORY__HPP

#include "chart.hpp"
#include "machine.hpp"
#include "tree_builder.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <vector>
#endif

// The memory of a parser. While compiling it is made of arrays, whose sizes are
// constants. In a program that runs it comes from the heap.
//
// Most texts need a small part of what the worst one of the same length would.
// So the first try gets what is usual, and each other one four times as much.

#if defined(__cpp_lib_constexpr_vector)
#define CTPARSING_CONSTEXPR_VECTOR constexpr
#else
#define CTPARSING_CONSTEXPR_VECTOR inline
#endif

namespace ctparsing::detail {

/// Whether a constant is being made, and not a program running.
constexpr bool is_constant_evaluated() noexcept {
#if defined(_MSC_VER) && _MSC_VER < 1925 && !defined(__clang__)
  return true; // Nobody knows there.
#else
  return __builtin_is_constant_evaluated();
#endif
}

/// The sizes of the memory of a parser.
struct parse_sizes {
  std::size_t symbols;   ///< of the grammar
  std::size_t registers; ///< of the machine
  std::size_t words;     ///< to remember its failures
  std::size_t slots;     ///< of its stack
  std::size_t items;     ///< of the chart
  std::size_t tokens;
  std::size_t nodes; ///< of the tree

  /// How many ints that makes, without those of the tree.
  constexpr std::uint64_t ints() const noexcept {
    return std::uint64_t{9} * items + 2 * symbols + 2 * registers + slots +
           3 * tokens;
  }
  /// Whether ints can number them all, and a pointer can reach them.
  constexpr bool are_possible() const noexcept {
    constexpr std::uint64_t most = 0x7FFFFFFF;
    return items <= most && slots <= most && nodes <= most && words <= most &&
           ints() <= static_cast<std::size_t>(-1) / 8;
  }
};

/// The last level that a compiler tries. That is enough for a list of two
/// hundred items whose rule calls itself at its end, which takes the square.
inline constexpr int last_level = 3;

/// A size at some level. What no int can count stays too much at all levels.
constexpr std::size_t size_at(std::uint64_t usual, int level) noexcept {
  constexpr std::uint64_t too_much = std::uint64_t{1} << 31;
  for (; level > 0 && usual < too_much; --level) {
    usual *= 4;
  }
  return static_cast<std::size_t>(usual < too_much ? usual : too_much);
}

/// How much memory a parser gets for a text of some length.
constexpr parse_sizes sizes_for(const grammar_view &g, std::size_t length,
                                int level) noexcept {
  std::uint64_t loops = 0; // the most that a terminal has
  for (int i = 0; i < g.code_count; ++i) {
    if (g.code[i].kind == op::whole &&
        static_cast<std::uint64_t>(g.code[i].b) > loops) {
      loops = static_cast<std::uint64_t>(g.code[i].b);
    }
  }
  const auto width = static_cast<std::uint64_t>(g.rhs_count);
  const std::uint64_t bytes = length;
  parse_sizes sizes{};
  sizes.symbols = static_cast<std::size_t>(g.sym_count) + 1;
  sizes.registers = registers_for(g);
  sizes.words = size_at(loops * (bytes + 1) / 64 + 1, 0);
  sizes.slots = size_at(12 * bytes + 256, level);
  sizes.items = size_at((8 + width / 8) * bytes / 2 + width + 256, level);
  sizes.tokens = length + 1;
  sizes.nodes = size_at(2 * bytes + 64, level);
  return sizes;
}

/// The memory of a parser, which belongs to somebody else.
struct parser_room {
  chart_room items;
  machine_room matcher;
  // For each token: its terminal, and where it is in the text.
  int *token_symbol;
  int *token_at;
  int *token_length;
};

/// The memory of a parser while compiling. GCC keeps the elements that are in
/// use in a list, so what grows together has to be in arrays of its own.
template <const parse_sizes &Sizes> struct parser_memory {
  int at[Sizes.items]{};
  int asker[Sizes.items]{};
  int set[Sizes.items]{};
  int prev[Sizes.items]{};
  int child[Sizes.items]{};
  int link[Sizes.items]{};
  int done[Sizes.items]{};
  int older[Sizes.items]{};
  int seen[Sizes.items]{};
  int newest[Sizes.symbols]{};
  int wanted[Sizes.symbols]{};
  int number[Sizes.registers]{};
  int place[Sizes.registers]{};
  int stack[Sizes.slots]{};
  std::uint64_t dead[Sizes.words]{};
  int token_symbol[Sizes.tokens]{};
  int token_at[Sizes.tokens]{};
  int token_length[Sizes.tokens]{};
  task tasks[Sizes.nodes]{};
  stored_node kids[Sizes.nodes]{};

  constexpr parser_room room() noexcept {
    return {{Sizes.items, at, asker, set, prev, child, link, done, older, seen,
             newest, wanted},
            {number, place, stack, Sizes.slots, dead, Sizes.words},
            token_symbol,
            token_at,
            token_length};
  }
  /// For a tree that goes to `nodes`, which has to be as long as the others.
  constexpr tree_room tree(stored_node *nodes) noexcept {
    return {Sizes.nodes, tasks, kids, nodes};
  }
};

/// The memory of a parser on the heap. A template only so that nobody pays for
/// it who doesn't use it.
template <typename Int> struct heap_memory {
  std::vector<Int> numbers;
  std::vector<std::uint64_t> dead;

  CTPARSING_CONSTEXPR_VECTOR explicit heap_memory(const parse_sizes &sizes)
      : numbers(static_cast<std::size_t>(sizes.ints())), dead(sizes.words) {}

  CTPARSING_CONSTEXPR_VECTOR parser_room
  room(const parse_sizes &sizes) noexcept {
    int *next = numbers.data();
    const auto take = [&next](std::size_t count) {
      int *const first = next;
      next += count;
      return first;
    };
    parser_room all{};
    chart_room &items = all.items;
    items.items = sizes.items;
    for (int **array :
         {&items.at, &items.asker, &items.set, &items.prev, &items.child,
          &items.link, &items.done, &items.older, &items.seen}) {
      *array = take(sizes.items);
    }
    items.newest = take(sizes.symbols);
    items.wanted = take(sizes.symbols);
    all.matcher.number = take(sizes.registers);
    all.matcher.place = take(sizes.registers);
    all.matcher.stack = take(sizes.slots);
    all.matcher.slots = sizes.slots;
    all.matcher.dead = dead.data();
    all.matcher.words = sizes.words;
    for (int **array : {&all.token_symbol, &all.token_at, &all.token_length}) {
      *array = take(sizes.tokens);
    }
    return all;
  }
};

} // namespace ctparsing::detail

#endif
