#ifndef CTLARK__RULE_MAKER__HPP
#define CTLARK__RULE_MAKER__HPP

#include "ast.hpp"
#include "grammar.hpp"
#include "names.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#endif

// Makes productions of the alternatives of each rule.
//
// A production is a row of symbols. Everything else that a rule can have, such
// as groups, choices and repetitions, becomes a rule of its own, whose children
// go to the rule around it.

namespace ctlark::detail {

/// A symbol in a production.
struct cpart {
  int sym;
  /// Whether its token is left out of the tree.
  bool dropped;
};

/// Tables is grammar_tables in compile.hpp.
template <typename Tables> struct rule_maker {
  using lim = typename Tables::lim;

  Tables &g;
  int current_rule = 0; ///< whose productions are being made
  int helper_count = 0; ///< the rules that no grammar names

  // The symbols of these productions. Those of a group come after those of the
  // rule around it. They are members, because Visual Studio takes a reference
  // to a local variable of another call of lower() for the variable of the same
  // name in this one.
  cpart parts[static_cast<std::size_t>(lim::parts)]{};
  int part_count = 0;

  /// For each rule: 1 + its last production.
  int last_prod[static_cast<std::size_t>(lim::syms)]{};

  constexpr void make() noexcept {
    for (int i = 0; i < g.alt_count && g.ok; ++i) {
      if (g.alts[i].alias_off >= 0 && g.syms[g.alts[i].sym].inlined) {
        g.fail("ctlark: a rule with _ can't have an alias",
               g.name_of(g.alts[i].sym));
      }
      if (i == 0 || g.alts[i].sym != current_rule) {
        name_patterns(i);
      }
      part_count = 0;
      current_rule = g.alts[i].sym;
      lower(g.alts[i].root, 0);
      add_prod(g.alts[i].sym, 0, g.alts[i].alias_off, g.alts[i].alias_len);
    }
  }

private:
  constexpr void add_part(cpart one) noexcept {
    if (part_count >= lim::parts) {
      g.fail("ctlark: rule alternative too long");
      return;
    }
    parts[part_count++] = one;
  }

  /// Makes a production of the parts from `begin` on.
  constexpr void add_prod(int lhs, int begin, int alias_off = -1,
                          int alias_len = 0, int nones = 0) noexcept {
    const int len = part_count - begin;
    if (g.prod_count >= lim::prods || g.rhs_count + len >= lim::rhs) {
      g.fail("ctlark: grammar too large (productions)");
      return;
    }
    const int off = g.rhs_count;
    for (int i = begin; i < part_count; ++i) {
      g.rhs_pool[g.rhs_count] = parts[i].sym;
      g.rhs_dropped[g.rhs_count++] = parts[i].dropped;
    }
    g.rhs_pool[g.rhs_count++] = ~g.prod_count;
    g.prods[g.prod_count++] =
        cprod{lhs, off, len, alias_off, alias_len, nones, 0};
    if (last_prod[lhs] == 0) {
      g.syms[lhs].first_prod = g.prod_count;
    } else {
      g.prods[last_prod[lhs] - 1].next = g.prod_count;
    }
    last_prod[lhs] = g.prod_count;
  }

  constexpr int new_helper() noexcept {
    const int s = g.intern(numbered_name{"__h", helper_count++}.view(), false);
    g.syms[s].defined = true;
    g.syms[s].splice = true;
    return s;
  }

  /// Puts the names of terminals into the place of all texts and regexes in a
  /// rule, whose alternatives begin with `first`. lark gives numbers to those
  /// without a name from the innermost ones to the outermost ones, and there
  /// from the left to the right. So this lists them from the outside to the
  /// inside and from the right to the left, and then goes back.
  constexpr void name_patterns(int first) noexcept {
    int end = first;
    while (end < g.alt_count && g.alts[end].sym == g.alts[first].sym) {
      ++end;
    }
    part_count = 0;
    for (int i = end; i > first; --i) {
      add_part({g.alts[i - 1].root, g.alts[i - 1].alias_off >= 0});
    }
    for (int i = 0; i < part_count && g.ok; ++i) {
      list_inside(parts[i].sym, parts[i].dropped);
    }
    for (int i = part_count; i > 0 && g.ok; --i) {
      name_pattern(parts[i - 1].sym);
    }
  }

  /// Lists what is inside of a part, from the right to the left. lark has one
  /// more level in a group and below an alias. Such a part comes once more.
  constexpr void list_inside(int node, bool comes_once_more) noexcept {
    const cnode &n = g.nodes[node];
    if (n.kind == pk::seq && comes_once_more) {
      return add_part({node, false});
    }
    if (n.kind == pk::str || n.kind == pk::rx) {
      return;
    }
    int from = part_count;
    for (int c = n.child; c >= 0; c = g.nodes[c].sib) {
      if (g.nodes[c].kind != pk::rref && g.nodes[c].kind != pk::tref) {
        add_part({c, n.kind != pk::alt});
      }
    }
    for (int to = part_count - 1; from < to; ++from, --to) {
      const cpart other = parts[from];
      parts[from] = parts[to];
      parts[to] = other;
    }
  }

  constexpr void name_pattern(int node) noexcept {
    const pk kind = g.nodes[node].kind;
    if (kind == pk::str || kind == pk::rx) {
      g.nodes[node].a = g.terminal_for(node);
      g.nodes[node].kind = pk::tref;
      g.nodes[node].flags = kind == pk::str ? by_text : by_regex;
    }
  }

  /// Adds the parts that one node stands for.
  constexpr void lower(int node, int depth) noexcept {
    if (!g.ok) {
      return;
    }
    if (depth > lim::max_depth) {
      g.fail("ctlark: rule body too deeply nested");
      return;
    }
    const cnode &n = g.nodes[node];
    switch (n.kind) {
    case pk::seq:
      for (int c = n.child; c >= 0; c = g.nodes[c].sib) {
        lower(c, depth + 1);
      }
      return;
    case pk::rref:
      return add_part({n.a, false});
    case pk::tref:
      return add_part({n.a, is_dropped(n)});
    case pk::rep:
      if (n.b != none && (n.a != 0 || n.b != 1)) {
        return lower_repeat(node, depth);
      }
      return lower_group(node, depth);
    default:
      return lower_group(node, depth);
    }
  }

  /// Whether the token of a terminal is left out of the tree. That is so for a
  /// text in a rule, and for a name with a _.
  constexpr bool is_dropped(const cnode &n) const noexcept {
    return n.flags == by_text ||
           (n.flags == by_name && g.name_of(n.a)[0] == '_');
  }

  /// A group is a rule of its own, whose children go to the rule around it.
  constexpr void lower_group(int node, int depth) noexcept {
    const bool is_loop =
        g.nodes[node].kind == pk::rep && g.nodes[node].b == none;
    const bool can_be_empty =
        g.nodes[node].kind == pk::rep && g.nodes[node].a == 0;
    const int rule = new_helper();
    const int begin = part_count;
    if (is_loop) {
      add_part({rule, false}); // read it once more
    }
    for (int c = g.nodes[node].child; c >= 0; c = g.nodes[c].sib) {
      lower(c, depth + 1);
      add_prod(rule, begin);
      if (is_loop && !can_be_empty) {
        add_prod(rule, begin + 1);
      }
      part_count = begin;
    }
    if (can_be_empty) {
      const bool has_nones = (g.nodes[node].flags & leaves_none) != 0;
      const int nones = has_nones && g.ok ? most_children(node) : 0;
      if (nones == too_many) {
        g.fail("ctlark: an optional part [...] has too many parts");
      }
      add_prod(rule, begin, -1, 0, nones);
    }
    add_part({rule, false});
  }

  static constexpr int too_many = 4096;

  /// How many children a part leaves in the tree of its rule. lark counts a
  /// loop as none, and takes the longest one of some alternatives.
  constexpr int most_children(int node) const noexcept {
    const cnode &n = g.nodes[node];
    const bool keeps_all = g.syms[current_rule].bang;
    if (n.kind == pk::rref) {
      return g.syms[n.a].inlined ? 0 : 1;
    }
    if (n.kind == pk::tref) {
      return keeps_all || !is_dropped(n) ? 1 : 0;
    }
    int count = 0;
    for (int c = n.child; c >= 0; c = g.nodes[c].sib) {
      const int more = most_children(c);
      count = n.kind != pk::alt ? count + more : more > count ? more : count;
    }
    if (n.kind == pk::rep) { // lark makes a rule of 50 rounds and more
      count *= n.b == none || n.b >= 50 ? 0 : n.b;
    }
    return count < too_many ? count : too_many;
  }

  /// x~2..4 becomes x x y y, where y is an x that can be left out.
  constexpr void lower_repeat(int node, int depth) noexcept {
    const int low = g.nodes[node].a;
    const int high = g.nodes[node].b;
    const int begin = part_count;
    lower(g.nodes[node].child, depth + 1);
    const int end = part_count;
    int maybe = 0;
    if (high > low) {
      maybe = new_helper();
      add_prod(maybe, begin);
      add_prod(maybe, end);
    }
    part_count = begin;
    for (int copy = 0; copy < low && g.ok; ++copy) {
      for (int i = begin; i < end; ++i) {
        add_part(parts[i]);
      }
    }
    for (int copy = low; copy < high && g.ok; ++copy) {
      add_part({maybe, false});
    }
  }
};

} // namespace ctlark::detail

#endif
