#ifndef CTPARSING__READ_TEXT__HPP
#define CTPARSING__READ_TEXT__HPP

#include "earley.hpp"
#include "heap_array.hpp"
#include "parse_memory.hpp"
#include "parse_tree.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#endif

// How a text becomes a tree that owns its nodes. Nobody knows how much memory
// that takes, so it begins with a guess, and begins again with more.

namespace ctparsing::detail {

inline constexpr std::size_t most_ints = 0x7FFFFFFF;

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
template <typename Grammar>
CTPARSING_CONSTEXPR_VECTOR parse_failure read_text(heap_tree &tree, int start) {
  if (start == none) {
    return no_start;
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
