#ifndef CTPARSING__PARSE_TREE__HPP
#define CTPARSING__PARSE_TREE__HPP

#include "../ctll/utilities.hpp"
#include "heap_array.hpp"
#include "line_marks.hpp"
#include "node.hpp"
#include "tree_text.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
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

/// A tree with its text, both on the heap.
struct heap_tree {
  const grammar_view *grammar = nullptr;
  int id = none;
  heap_array<stored_node> nodes{};
  tree_text text{};
  line_marks marks{};

  CTPARSING_CONSTEXPR_VECTOR heap_tree() noexcept = default;
  CTPARSING_CONSTEXPR_VECTOR heap_tree(const grammar_view *of,
                                       tree_text with) noexcept
      : grammar(of), text(static_cast<tree_text &&>(with)),
        marks(text.view().size()) {}
  /// A copy of a tree, with all that lies before its root. That is more than
  /// what belongs to it, but never less.
  CTPARSING_CONSTEXPR_VECTOR explicit heap_tree(const place &root)
      : grammar(root.grammar), id(root.id),
        nodes(root.nodes, static_cast<std::size_t>(id) + 1),
        text(std::string_view{root.text,
                              static_cast<std::size_t>(root.nodes[id].end)}),
        marks(text.view().size()) {}

  CTPARSING_CONSTEXPR_VECTOR place where() const noexcept {
    return {grammar, text.view().data(), nodes.data(), &marks, id};
  }
  CTPARSING_CONSTEXPR_VECTOR heap_tree rooted(int other) && noexcept {
    id = other;
    return static_cast<heap_tree &&>(*this);
  }
};

} // namespace detail

/// A tree that was made while a program ran. It owns its nodes and its text.
CTLL_EXPORT using parse_tree = basic_node<detail::heap_tree>;

/// A tree that can be a constant. It owns its nodes and its text, too.
CTLL_EXPORT template <std::size_t Length>
using constant_tree = basic_node<detail::array_memory<Length>>;

} // namespace ctparsing

#endif
