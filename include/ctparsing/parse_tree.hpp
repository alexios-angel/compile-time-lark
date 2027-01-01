#ifndef CTPARSING__PARSE_TREE__HPP
#define CTPARSING__PARSE_TREE__HPP

#include "../ctll/utilities.hpp"
#include "earley.hpp"
#include "node.hpp"
#include "parse_memory.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#include <vector>
#endif

// Trees that own all that belongs to them, with a copy of the text. One is made
// of arrays, so that it can be a constant. The other one is on the heap, and as
// long as it has to be.

namespace ctparsing {

namespace detail {

/// A tree with its text, of at most Length bytes with a '\0' at the end.
template <std::size_t Length> struct array_memory {
  static constexpr std::size_t node_count = 2 * Length + 64;

  const grammar_view *grammar = nullptr;
  int id = none;
  stored_node nodes[node_count]{};
  char text[Length]{};

  constexpr place where() const noexcept {
    return {grammar, text, nodes, nullptr, id};
  }
  constexpr array_memory rooted(int other) && noexcept {
    array_memory moved = *this;
    moved.id = other;
    return moved;
  }
};

// What uses a std::vector is a template, so that nobody pays for it who doesn't
// use it.

/// A mark for each `mark_distance` bytes of a text.
template <typename Position>
CTPARSING_CONSTEXPR_VECTOR std::vector<Position>
marks_of(std::string_view text) {
  std::vector<Position> marks(text.size() / mark_distance + 1);
  Position at{};
  for (std::size_t i = 0; i < marks.size(); ++i) {
    at = locate(text, i * mark_distance, at);
    marks[i] = at;
  }
  return marks;
}

/// A tree with its text, both on the heap.
template <typename Node> struct basic_heap_tree {
  const grammar_view *grammar = nullptr;
  int id = none;
  std::vector<Node> nodes{};
  std::vector<char> text{};
  std::vector<source_position> marks{};

  CTPARSING_CONSTEXPR_VECTOR basic_heap_tree() noexcept = default;
  /// A copy of a tree, with all that lies before its root. That is more than
  /// what belongs to it, but never less.
  CTPARSING_CONSTEXPR_VECTOR explicit basic_heap_tree(const place &root)
      : grammar(root.grammar), id(root.id),
        nodes(root.nodes, root.nodes + id + 1),
        text(root.text, root.text + root.nodes[id].end),
        marks(marks_of<source_position>(
            std::string_view{text.data(), text.size()})) {}

  CTPARSING_CONSTEXPR_VECTOR place where() const noexcept {
    return {grammar, text.data(), nodes.data(), marks.data(), id};
  }
  CTPARSING_CONSTEXPR_VECTOR basic_heap_tree rooted(int other) && noexcept {
    id = other;
    return static_cast<basic_heap_tree &&>(*this);
  }
};
using heap_tree = basic_heap_tree<stored_node>;

} // namespace detail

/// A tree that was made while a program ran. It owns its nodes and its text.
CTLL_EXPORT using parse_tree = basic_node<detail::heap_tree>;

/// A tree that can be a constant. It owns its nodes and its text, too.
CTLL_EXPORT template <std::size_t Length>
using constant_tree = basic_node<detail::array_memory<Length>>;

namespace detail {

/// Makes the tree of what a parser has read. Gives false if that isn't possible
/// with any amount of memory.
template <typename Parser>
CTPARSING_CONSTEXPR_VECTOR bool build_on_heap(std::vector<stored_node> &nodes,
                                              const Parser &p) {
  for (int level = 0;; ++level) {
    const std::size_t size =
        size_at(2 * static_cast<std::uint64_t>(p.token_count) + 64, level);
    if (size > 0x7FFFFFFF) {
      return false;
    }
    std::vector<task> tasks(size);
    std::vector<stored_node> kids(size);
    nodes.resize(size);
    tree_builder<Parser> builder{
        p, {size, tasks.data(), kids.data(), nodes.data()}};
    builder.build();
    if (!builder.overflow) {
      nodes.resize(static_cast<std::size_t>(builder.node_count));
      nodes.shrink_to_fit();
      return true;
    }
  }
}

/// Reads a text, with more and more memory until that is enough.
template <typename Tracer = null_tracer>
CTPARSING_CONSTEXPR_VECTOR parse_failure
parse_on_heap(std::vector<stored_node> &nodes, const grammar_view &g,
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

/// Reads a text into a tree on the heap. The start rule is `none` if the
/// grammar doesn't have it.
template <typename Grammar>
CTPARSING_CONSTEXPR_VECTOR parse_failure read_text(heap_tree &tree,
                                                   std::string_view text,
                                                   int start) {
  tree.grammar = &Grammar::view;
  tree.text.assign(text.begin(), text.end());
  tree.marks = marks_of<source_position>(text);
  if (start == none) {
    return no_start;
  }
  const parse_failure failure =
      parse_on_heap(tree.nodes, Grammar::view, text, start);
  tree.id = static_cast<int>(tree.nodes.size()) - 1;
  return failure;
}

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
  std::vector<stored_node> nodes{};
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

} // namespace detail

} // namespace ctparsing

#endif
