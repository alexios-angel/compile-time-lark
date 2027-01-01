#ifndef CTPARSING__TREE_BUILDER__HPP
#define CTPARSING__TREE_BUILDER__HPP

#include "grammar.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#endif

// From the chart to the tree, shaped as lark shapes it:
//
//   * helper rules for groups and repetitions, and rules named _like_this,
//     leave their children to the rule around them
//   * a ?rule with a single child leaves that child
//   * texts in rules, and terminals named _LIKE_THIS, are dropped, but not
//     from a !rule
//   * an alternative with an alias is named after it
//   * an optional part [x] that isn't there leaves a None for each child that
//     it could have had

namespace ctparsing::detail {

/// What a node is that stands for an optional part that isn't there.
inline constexpr int no_part = -0x7FFFFFFF;

/// A token, a tree, or a None. The children of a tree lie side by side, before
/// the tree itself, and the root is the last node.
struct stored_node {
  int what;   ///< a token's terminal, ~the production of a tree, or `no_part`
  int begin;  ///< where it begins in the text, with the tokens that it drops
  int end;    ///< the place behind it
  int first;  ///< the first child
  int count;  ///< of children. Only a tree has some.
  int parent; ///< none for the root

  constexpr bool is_token() const noexcept { return what >= 0; }
  constexpr bool is_none() const noexcept { return what == no_part; }
  constexpr bool is_tree() const noexcept { return !is_token() && !is_none(); }
};

enum class work : std::uint8_t {
  read,   // the children of finished item a. b: whether it keeps all tokens
  token,  // token a, which is terminal b
  absent, // a None before token a
  close   // finished item a, whose children begin at b
};
struct task {
  work what;
  int a;
  int b;
};

/// The memory of a tree builder.
struct tree_room {
  std::size_t size;  ///< of each array
  task *tasks;       ///< what is still to do
  stored_node *kids; ///< the nodes that don't have a parent yet
  stored_node *nodes;
};

/// Does without recursion: a text can nest deeper than a compiler wants to
/// follow.
template <typename Parser> struct tree_builder : tree_room {
  const Parser &p;
  bool overflow = false;
  int task_count = 0;
  int kid_count = 0;
  int node_count = 0;

  constexpr tree_builder(const Parser &parsed, const tree_room &room) noexcept
      : tree_room{room}, p{parsed} {}

  constexpr void build() noexcept {
    push(work::read, p.items.done[0], false);
    while (task_count > 0 && !overflow) {
      const task next = tasks[--task_count];
      switch (next.what) {
      case work::read:
        read(next.a, next.b != 0);
        break;
      case work::token:
        add_token(next.a, next.b);
        break;
      case work::absent:
        add_kid({no_part, place_of(next.a), place_of(next.a), 0, 0, none});
        break;
      case work::close:
        close(next.a, next.b);
        break;
      }
    }
    // A start rule that left its children, or none at all, is a tree as well.
    if (kid_count != 1) {
      add_tree(p.items.link[p.items.done[0]], 0);
    }
    if (!overflow) {
      place(kids[0]);
    }
  }

private:
  /// The production of an item that has read all of it.
  constexpr int production_of(int item) const noexcept {
    return ~p.g.rhs_pool[p.items.at[item]];
  }

  constexpr void push(work what, int a, int b) noexcept {
    if (task_count == static_cast<int>(size)) {
      overflow = true;
      return;
    }
    tasks[task_count++] = {what, a, b};
  }

  constexpr void read(int finished, bool keep_all) noexcept {
    const auto &items = p.items;
    const auto &g = p.g;
    const int item = items.link[finished];
    const int production = production_of(item);
    const csym &rule = g.syms[g.prods[production].lhs];
    p.trace_choice(production, item);
    if (!rule.splice) {
      keep_all = rule.bang;
      if (!rule.inlined) {
        push(work::close, item, kid_count);
      }
    }
    // From the last symbol to the first, which then lies on top.
    for (int part = item; items.prev[part] != 0; part = items.prev[part]) {
      const int symbol = g.rhs_pool[items.at[part] - 1];
      if (items.child[part] != 0) {
        push(work::read, items.child[part], keep_all);
      } else if (keep_all || !g.rhs_dropped[items.at[part] - 1]) {
        push(work::token, items.set[items.prev[part]], symbol);
      }
    }
    for (int i = 0; i < g.prods[production].nones; ++i) {
      push(work::absent, items.set[item], 0);
    }
  }

  /// Where a token begins, or the end of the text if there are no more.
  constexpr int place_of(int token) const noexcept {
    return token < p.token_count ? p.token_at[token]
                                 : static_cast<int>(p.text.size());
  }

  constexpr void close(int item, int first_kid) noexcept {
    const cprod &from = p.g.prods[production_of(item)];
    if (from.alias_off >= 0 || !p.g.syms[from.lhs].cond ||
        kid_count - first_kid != 1) {
      add_tree(item, first_kid);
    }
  }

  constexpr void add_token(int token, int terminal) noexcept {
    const int begin = p.token_at[token];
    add_kid({terminal, begin, begin + p.token_length[token], 0, 0, none});
  }

  /// The nodes from `first_kid` on become the children of a new one.
  constexpr void add_tree(int item, int first_kid) noexcept {
    const int first = node_count;
    const int from = p.items.set[p.items.asker[item]];
    const int to = p.items.set[item];
    const int begin = place_of(from);
    const int end =
        from < to ? p.token_at[to - 1] + p.token_length[to - 1] : begin;
    for (int i = first_kid; i < kid_count; ++i) {
      place(kids[i]);
    }
    kid_count = first_kid;
    add_kid(
        {~production_of(item), begin, end, first, node_count - first, none});
  }

  /// Gives a node its place, which is what its children need to know.
  constexpr void place(const stored_node &kid) noexcept {
    for (int i = 0; i < kid.count; ++i) {
      nodes[kid.first + i].parent = node_count;
    }
    nodes[node_count++] = kid;
  }

  constexpr void add_kid(const stored_node &kid) noexcept {
    if (node_count + kid_count == static_cast<int>(size)) {
      overflow = true;
      return;
    }
    kids[kid_count++] = kid;
  }
};

} // namespace ctparsing::detail

#endif
