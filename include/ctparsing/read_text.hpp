#ifndef CTPARSING__READ_TEXT__HPP
#define CTPARSING__READ_TEXT__HPP

#include "earley.hpp"
#include "heap_array.hpp"
#include "late_automaton.hpp"
#include "parse_memory.hpp"
#include "parse_tree.hpp"
#include "shift_reduce.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#endif

// How a text becomes a tree that owns its nodes.
//
// Earley's parser reads every text. Where a grammar has tables for the fast
// parser, a program that runs asks that one first. What it can't read either is
// wrong, or Earley's parser knows better, and words the error.

namespace ctparsing::detail {

inline constexpr std::size_t most_ints = 0x7FFFFFFF;

// The fast parser

/// The memory of the fast parser. Most texts aren't deep, so the stack begins
/// with a few elements that need no heap.
struct growing_room : stack_room {
  static constexpr int few = 64;
  stacked few_stacked[few];
  stored_node few_kids[few];
  heap_array<stacked> more_stacked{};
  heap_array<stored_node> more_kids{};
  heap_array<stored_node> tree;

  explicit growing_room(int first) : tree(static_cast<std::size_t>(first)) {
    stack = few_stacked;
    kids = few_kids;
    nodes = tree.data();
    most = {few, few, first};
  }
  growing_room(const growing_room &) = delete;
  growing_room &operator=(const growing_room &) = delete;

  CTPARSING_RARE stack_room grow(stack_counts used, stack_counts more) {
    make_room(more_stacked, stack, most.stacked, used.stacked, more.stacked);
    make_room(tree, nodes, most.nodes, used.nodes, more.nodes);
    const stored_node *const before = kids;
    const heap_array<stored_node> old =
        make_room(more_kids, kids, most.kids, used.kids, more.kids);
    for (int i = 0; kids != before && i < used.stacked; ++i) {
      stack[i].first = kids + (stack[i].first - before);
    }
    return *this;
  }

private:
  /// Makes an array twice as long as it has to be, if it is too short and ints
  /// can still count its elements. Gives the array that was there before.
  template <typename T>
  static heap_array<T> make_room(heap_array<T> &longer, T *&all, int &size,
                                 int used, int more) {
    const std::size_t wanted =
        2 * (static_cast<std::size_t>(used) + static_cast<std::size_t>(more));
    if (size - used >= more || wanted > most_ints) {
      return {};
    }
    heap_array<T> made(wanted);
    made.copy(all, static_cast<std::size_t>(used));
    all = made.data();
    size = static_cast<int>(wanted);
    heap_array<T> old = static_cast<heap_array<T> &&>(longer);
    longer = static_cast<heap_array<T> &&>(made);
    return old;
  }
};

/// Reads the text of a tree with the tables of its grammar. Says whether that
/// gave a tree. A template only so that nobody pays for it who doesn't use it.
template <typename Tree>
bool read_with_tables(Tree &tree, const automaton_view &a) {
  const std::string_view text = tree.text.view();
  if (text.size() > most_ints) {
    return false;
  }
  growing_room room(static_cast<int>(text.size() / 8) + 64);
  const int count = read_fast(a, *tree.grammar, text, room);
  if (count <= 0) {
    return false;
  }
  tree.nodes = static_cast<heap_array<stored_node> &&>(room.tree);
  tree.nodes.shorten(static_cast<std::size_t>(count));
  tree.id = count - 1;
  return true;
}

// Earley's parser

/// Makes the tree of what a parser has read. Gives false if that isn't possible
/// with any amount of memory.
template <typename Parser>
CTPARSING_CONSTEXPR_VECTOR bool build_on_heap(heap_array<stored_node> &nodes,
                                              const Parser &p) {
  for (int level = 0;; ++level) {
    const std::size_t size =
        size_at(2 * static_cast<std::uint64_t>(p.token_count) + 64, level);
    if (size > most_ints) {
      return false;
    }
    std::vector<task> tasks(size);
    std::vector<stored_node> kids(size);
    nodes = heap_array<stored_node>(size);
    tree_builder<Parser> builder{
        p, {size, tasks.data(), kids.data(), nodes.data()}};
    builder.build();
    if (!builder.overflow) {
      nodes.shorten(static_cast<std::size_t>(builder.node_count));
      return true;
    }
  }
}

/// Reads a text, with more and more memory until that is enough.
template <typename Tracer = null_tracer>
CTPARSING_CONSTEXPR_VECTOR parse_failure
parse_on_heap(heap_array<stored_node> &nodes, const grammar_view &g,
              std::string_view text, int start) {
  parse_failure failure{};
  for (int level = 0;; ++level) {
    const parse_sizes sizes = sizes_for(g, text.size(), level);
    if (!sizes.are_possible()) {
      failure.kind = perr::overflow;
      return failure;
    }
    heap_memory<int> memory{sizes};
    parser<Tracer> p{g, text, memory.room(sizes)};
    p.run(start);
    failure = p.failure;
    if (failure.kind == perr::nothing && !build_on_heap(nodes, p)) {
      failure.kind = perr::overflow;
      return failure;
    }
    if (failure.kind != perr::overflow) {
      return failure;
    }
  }
}

inline constexpr parse_failure no_start{perr::no_start};

/// Reads the text of a tree on the heap. The start rule is `none` if the
/// grammar doesn't have it.
template <typename Grammar, int Usual>
CTPARSING_CONSTEXPR_VECTOR parse_failure read_text(heap_tree &tree, int start) {
  if (start == none) {
    return no_start;
  }
  if (!is_constant_evaluated() && start == Usual) {
    const automaton_view *const tables = find_tables<Grammar, Usual>();
    if (tables != nullptr && read_with_tables(tree, *tables)) {
      return {};
    }
  }
  const parse_failure failure =
      parse_on_heap(tree.nodes, Grammar::view, tree.text.view(), start);
  tree.id = static_cast<int>(tree.nodes.size()) - 1;
  return failure;
}

// Literals

/// The sizes of the memory for all literals that are about as long.
template <typename Grammar, std::size_t Length, int Level>
struct literal_sizes {
  static constexpr parse_sizes sizes = sizes_for(Grammar::view, Length, Level);
};

/// Keeps the nodes, if there is enough room for them.
template <std::size_t Length>
constexpr void keep(array_memory<Length> &tree, parse_failure &failure,
                    const stored_node *nodes, int count) noexcept {
  if (static_cast<std::size_t>(count) > tree.node_count) {
    failure.kind = perr::overflow;
    return;
  }
  tree.id = copy_all(nodes, count, tree.nodes) - 1;
}

/// Reads a text while compiling.
template <typename Grammar, int Level, std::size_t Length>
constexpr parse_failure read_with_arrays(array_memory<Length> &tree,
                                         std::string_view text,
                                         int start) noexcept {
  using memory_sizes = literal_sizes<Grammar, Length, Level>;
  const auto tables = Grammar::tables; // GCC 9 would copy it for each element
  parser_memory<memory_sizes::sizes> memory{};
  parse_result<memory_sizes::sizes.nodes> made{};
  parse_into(made, tables.view(), text, start, memory.room(),
             memory.tree(made.nodes));
  keep(tree, made.failure, made.nodes, made.node_count);
  return made.failure;
}

/// Reads a text in a program that runs, where big arrays would take the stack.
template <typename Grammar, std::size_t Length>
parse_failure read_with_heap(array_memory<Length> &tree, std::string_view text,
                             int start) {
  heap_array<stored_node> nodes{};
  parse_failure failure = parse_on_heap(nodes, Grammar::view, text, start);
  keep(tree, failure, nodes.data(), static_cast<int>(nodes.size()));
  return failure;
}

/// Reads a text into a tree that is made of arrays.
template <typename Grammar, std::size_t Length>
constexpr parse_failure read_text(array_memory<Length> &tree,
                                  std::string_view text, int start) {
  tree.grammar = &Grammar::view;
  copy_sink{tree.text}.put(text);
  if (start == none) {
    return no_start;
  }
  const std::string_view copy{tree.text, text.size()};
  if (!is_constant_evaluated()) {
    return read_with_heap<Grammar>(tree, copy, start);
  }
  const parse_failure failure = read_with_arrays<Grammar, 0>(tree, copy, start);
  return failure.kind == perr::overflow
             ? read_with_arrays<Grammar, last_level>(tree, copy, start)
             : failure;
}

} // namespace ctparsing::detail

#endif
