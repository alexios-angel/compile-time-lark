#ifndef CTPARSING__PLACE__HPP
#define CTPARSING__PLACE__HPP

#include "output.hpp"
#include "position.hpp"
#include "tree_builder.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// How to walk through the nodes of a tree, without recursion and without
// memory: a text can nest deeper than a compiler or a stack wants to follow.

namespace ctparsing::detail {

/// How many bytes lie between two marks. Each mark knows its line and column,
/// so that nobody has to count them from the begin of a long text.
inline constexpr std::size_t mark_distance = 256;

/// A node of a tree, and what it takes to tell all about it.
struct place {
  const grammar_view *grammar;
  const char *text;
  const stored_node *nodes;
  const source_position *marks; ///< of the text, or none
  int id;

  constexpr const place &where() const noexcept { return *this; }
  constexpr place rooted(int other) const noexcept {
    return {grammar, text, nodes, marks, other};
  }

  constexpr bool is_token() const noexcept { return nodes[id].is_token(); }
  constexpr bool is_tree() const noexcept { return nodes[id].is_tree(); }
  constexpr bool is_none() const noexcept { return nodes[id].is_none(); }
  constexpr int first_child() const noexcept { return nodes[id].first; }
  constexpr int child_count() const noexcept { return nodes[id].count; }
  constexpr bool is_last_child() const noexcept {
    const stored_node &above = nodes[nodes[id].parent];
    return id + 1 == above.first + above.count;
  }
  /// The name of its terminal or of its rule. A None has none.
  constexpr std::string_view name() const noexcept {
    if (is_none()) {
      return {};
    }
    const int what = nodes[id].what;
    return what >= 0 ? grammar->name_of(what) : grammar->name_of_tree(~what);
  }
  /// What print() shows of it, without its children.
  constexpr std::string_view label() const noexcept {
    if (is_none()) {
      return "None";
    }
    return is_token() ? source() : name();
  }
  /// The part of the text that it was made from.
  constexpr std::string_view source() const noexcept {
    const int begin = nodes[id].begin;
    return std::string_view{text + begin,
                            static_cast<std::size_t>(nodes[id].end - begin)};
  }
  /// The line and the column of a byte of the text.
  constexpr source_position locate(int byte) const noexcept {
    const auto at = static_cast<std::size_t>(byte);
    return ctparsing::locate(std::string_view{text, at}, at,
                             marks == nullptr ? source_position{}
                                              : marks[at / mark_distance]);
  }
};

/// Goes from a tree to its children, and from the left to the right.
struct parents_first {
  static constexpr int first(const place &root) noexcept { return root.id; }
  static constexpr int next(const place &root, int id) noexcept {
    place at = root.rooted(id);
    if (at.child_count() > 0) {
      return at.first_child();
    }
    while (at.id != root.id && at.is_last_child()) {
      at.id = at.nodes[at.id].parent;
    }
    return at.id == root.id ? none : at.id + 1;
  }
};

/// Goes from the left to the right, and to a tree after all of its children.
struct children_first {
  static constexpr int first(const place &root) noexcept {
    place at = root;
    while (at.child_count() > 0) {
      at.id = at.first_child();
    }
    return at.id;
  }
  static constexpr int next(const place &root, int id) noexcept {
    if (id == root.id) {
      return none;
    }
    const place at = root.rooted(id);
    return at.is_last_child() ? at.nodes[id].parent
                              : first(root.rooted(id + 1));
  }
};

/// Whether two trees have the same names, texts and children.
constexpr bool is_same_tree(const place &one, const place &other) noexcept {
  place a = one;
  place b = other;
  while (a.id != none && b.id != none) {
    if (a.is_token() != b.is_token() || a.child_count() != b.child_count() ||
        a.name() != b.name() || (a.is_token() && a.source() != b.source())) {
      return false;
    }
    a.id = parents_first::next(one, a.id);
    b.id = parents_first::next(other, b.id);
  }
  return a.id == b.id;
}

/// Writes what repr(tree) gives in Python.
struct repr_format {
  template <typename Sink>
  constexpr void operator()(Sink &out, const place &root) const {
    place at = root;
    while (true) {
      begin(out, at);
      if (at.child_count() > 0) {
        at.id = at.first_child();
        continue;
      }
      while (at.id != root.id && at.is_last_child()) {
        at.id = at.nodes[at.id].parent;
        out.put("])");
      }
      if (at.id == root.id) {
        return;
      }
      out.put(", ");
      ++at.id;
    }
  }

private:
  /// Writes all of a node that has no children, or what comes before them.
  template <typename Sink>
  static constexpr void begin(Sink &out, const place &at) {
    if (at.is_none()) {
      out.put("None");
      return;
    }
    out.put(at.is_token() ? "Token(" : "Tree(");
    put_quoted(out, at.name());
    if (at.is_token()) {
      out.put(", ");
      put_quoted(out, at.source());
      out.put(")");
    } else {
      out.put(at.child_count() > 0 ? ", [" : ", [])");
    }
  }
};

/// Writes what tree.pretty() gives in Python: a line for each node, with its
/// children below it, further to the right.
struct pretty_format {
  std::string_view indent;

  template <typename Sink>
  constexpr void operator()(Sink &out, const place &root) const {
    place at = root;
    std::size_t level = 0;
    while (true) {
      put_times(out, indent, level);
      out.put(at.label());
      const place child = at.rooted(at.first_child());
      const bool is_one_line = at.child_count() == 1 && !child.is_tree();
      if (is_one_line) {
        out.put("\t");
        out.put(child.label());
      }
      out.put("\n");
      if (at.child_count() > 0 && !is_one_line) {
        at = child;
        ++level;
        continue;
      }
      for (; at.id != root.id && at.is_last_child(); --level) {
        at.id = at.nodes[at.id].parent;
      }
      if (at.id == root.id) {
        return;
      }
      ++at.id;
    }
  }
};

/// Writes the text of a token as it is.
struct value_format {
  template <typename Sink>
  constexpr void operator()(Sink &out, const place &root) const {
    out.put(root.source());
  }
};

} // namespace ctparsing::detail

#endif
