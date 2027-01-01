#ifndef CTLARK__TREE_BUILDER__HPP
#define CTLARK__TREE_BUILDER__HPP

#include "grammar.hpp"
#ifndef CTLARK_IN_A_MODULE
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

namespace ctlark::detail {

/// A token, or a tree. Its name lies in the grammar's string pool. For a token
/// `first` and `count` say where its value is in the text, for a tree where its
/// children are in the list of children.
struct rnode {
  bool is_token;
  int name_off;
  int name_len;
  int first;
  int count;
};

enum class work : std::uint8_t {
  read,  // the children of finished item a. b: whether it keeps all tokens
  token, // token a, which is terminal b
  close  // production a, whose children begin at b
};
struct task {
  work what;
  int a;
  int b;
};

/// The memory of a tree builder.
struct tree_room {
  std::size_t size; ///< of each array
  task *tasks;      ///< what is still to do
  int *kids;        ///< the nodes that don't have a parent yet
  rnode *nodes;
  int *children;
};

/// Does without recursion: a text can nest deeper than a compiler wants to
/// follow.
template <typename Parser> struct tree_builder : tree_room {
  const Parser &p;
  bool overflow = false;
  int task_count = 0;
  int kid_count = 0;
  int node_count = 0;
  int child_count = 0;

  constexpr tree_builder(const Parser &parsed, const tree_room &room) noexcept
      : tree_room{room}, p{parsed} {}

  /// Gives the root of the tree, which is the last node.
  constexpr int build(int start) noexcept {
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
      case work::close:
        close(next.a, next.b);
        break;
      }
    }
    // A start rule that left its children, or none at all, is a tree as well.
    if (kid_count != 1) {
      add_tree(p.g.syms[start].name_off, p.g.syms[start].name_len, 0);
    }
    return overflow ? none : kids[0];
  }

private:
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
    const int production = ~g.rhs_pool[items.at[item]];
    const csym &rule = g.syms[g.prods[production].lhs];
    p.trace_choice(production, item);
    if (!rule.splice) {
      keep_all = rule.bang;
      if (!rule.inlined) {
        push(work::close, production, kid_count);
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
  }

  constexpr void close(int production, int first_kid) noexcept {
    const cprod &from = p.g.prods[production];
    const csym &rule = p.g.syms[from.lhs];
    if (from.alias_off >= 0) {
      add_tree(from.alias_off, from.alias_len, first_kid);
    } else if (!rule.cond || kid_count - first_kid != 1) {
      add_tree(rule.name_off, rule.name_len, first_kid);
    }
  }

  constexpr void add_token(int token, int terminal) noexcept {
    const csym &symbol = p.g.syms[terminal];
    add_node(rnode{true, symbol.name_off, symbol.name_len, p.token_at[token],
                   p.token_length[token]});
  }

  /// The nodes from `first_kid` on become the children of a new one.
  constexpr void add_tree(int name_off, int name_len, int first_kid) noexcept {
    const int first = child_count;
    for (int i = first_kid; i < kid_count; ++i) {
      children[child_count++] = kids[i];
    }
    kid_count = first_kid;
    add_node(rnode{false, name_off, name_len, first, child_count - first});
  }

  constexpr void add_node(rnode node) noexcept {
    if (node_count == static_cast<int>(size)) {
      overflow = true;
      return;
    }
    nodes[node_count] = node;
    kids[kid_count++] = node_count++;
  }
};

} // namespace ctlark::detail

#endif
