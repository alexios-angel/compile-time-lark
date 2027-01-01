#ifndef CTPARSING__RULE_MAKER__HPP
#define CTPARSING__RULE_MAKER__HPP

#include "grammar_tables.hpp"

// Makes productions of the alternatives of each rule.
//
// A production is a row of symbols. Everything else that a rule can have, such
// as groups, choices and repetitions, becomes a rule of its own, whose children
// go to the rule around it. A template is no rule yet. Each use of it with
// other arguments makes one, which has its name.

namespace ctparsing::detail {

struct rule_maker {
  grammar_tables &g;
  int current_rule = 0; ///< whose productions are being made
  int arguments = none; ///< those of this rule, if a template made it
  int helper_count = 0; ///< the rules that no grammar names
  unique_rows groups{g.groups};

  constexpr void make() noexcept {
    for (int i = 0; i < g.alt_count && g.ok; i = end_of_rule(i)) {
      if (!g.syms[g.alts[i].sym].is_template()) {
        make_rule(g.alts[i].sym, i);
      }
    }
    // While it reads them, they become more.
    for (int i = 0; i < g.instance_count && g.ok; ++i) {
      arguments = g.instances[i].arguments;
      const int pattern = g.syms[g.instances[i].of].pattern;
      make_rule(g.instances[i].sym, g.templates[pattern].first_alt);
    }
  }

private:
  /// The place behind the alternatives of a rule, of which one is at `i`.
  constexpr int end_of_rule(int i) const noexcept {
    const int rule = g.alts[i].sym;
    while (i < g.alt_count && g.alts[i].sym == rule) {
      ++i;
    }
    return i;
  }

  constexpr void make_rule(int rule, int first) noexcept {
    current_rule = rule;
    const int end = end_of_rule(first);
    name_patterns(first, end);
    for (int i = first; i < end && g.ok; ++i) {
      if (g.alts[i].alias_off >= 0 && g.syms[rule].inlined) {
        g.fail("ctparsing: a rule with _ can't have an alias", g.name_of(rule));
      }
      g.part_count = 0;
      lower(g.alts[i].root, 0);
      add_prod(rule, 0, g.alts[i].alias_off, g.alts[i].alias_len);
    }
  }

  // Templates

  /// What the rule that is being made got for a parameter.
  constexpr int argument(int number) const noexcept {
    int node = g.nodes[arguments].child;
    for (; number > 0; --number) {
      node = g.nodes[node].sib;
    }
    return node;
  }
  /// The rule for a use of a template. lark tells two uses apart by the names
  /// of their arguments. So of "a" and A, which are the same terminal, the one
  /// that comes first says whether its tokens stay in the tree.
  constexpr int rule_of(int use) noexcept {
    const int param = g.nodes[use].b;
    const int of = param == none ? g.nodes[use].a : g.nodes[argument(param)].a;
    if (param != none) {
      g.check_arguments(of, use);
    }
    for (int i = 0; i < g.instance_count && g.ok; ++i) {
      if (g.instances[i].of == of &&
          has_arguments(g.instances[i].arguments, use)) {
        return g.instances[i].sym;
      }
    }
    return add_instance(of, use);
  }

  constexpr bool has_arguments(int row, int use) noexcept {
    int other = g.nodes[use].child;
    for (int c = g.nodes[row].child; c >= 0; c = g.nodes[c].sib) {
      if (g.nodes[c].a != named(other).a) {
        return false;
      }
      other = g.nodes[other].sib;
    }
    return true;
  }

  /// An argument as the name of a rule or of a terminal.
  constexpr cnode named(int node) noexcept {
    cnode n = g.nodes[node];
    if (n.kind == pk::param) {
      return g.nodes[argument(n.a)];
    }
    if (n.kind == pk::use) {
      n.a = rule_of(node);
      n.kind = pk::rref;
    }
    return n;
  }

  constexpr int add_instance(int of, int use) noexcept {
    const int row = g.add(pk::seq);
    int last = none;
    for (int c = g.nodes[use].child; c >= 0; c = g.nodes[c].sib) {
      const cnode n = named(c);
      last = g.link(row, last, g.add(n.kind, n.a, 0, n.flags));
    }
    if (g.sym_count >= g.most.sym_count ||
        g.instance_count >= g.most.instance_count) {
      g.fail("ctparsing: grammar too large (uses of templates)");
    }
    if (!g.ok) {
      return 0;
    }
    const int rule = g.sym_count++;
    g.syms[rule] = g.syms[of];
    g.syms[rule].pattern = none;
    g.instances[g.instance_count++] = {rule, of, row};
    return rule;
  }

  // Productions

  constexpr void add_part(cpart one) noexcept {
    if (g.part_count >= g.most.part_count) {
      g.fail("ctparsing: rule alternative too long");
      return;
    }
    g.parts[g.part_count++] = one;
  }

  /// Makes a production of the parts from `begin` on.
  constexpr void add_prod(int lhs, int begin, int alias_off = -1,
                          int alias_len = 0, int nones = 0) noexcept {
    const int len = g.part_count - begin;
    if (g.prod_count >= g.most.prod_count ||
        g.rhs_count + len >= g.most.rhs_count) {
      g.fail("ctparsing: grammar too large (productions)");
      return;
    }
    const int off = g.rhs_count;
    for (int i = begin; i < g.part_count; ++i) {
      g.rhs_pool[g.rhs_count] = g.parts[i].sym;
      g.rhs_dropped[g.rhs_count++] = g.parts[i].dropped;
    }
    g.rhs_pool[g.rhs_count++] = ~g.prod_count;
    g.prods[g.prod_count++] =
        cprod{lhs, off, len, alias_off, alias_len, nones, 0};
    if (g.last_prod[lhs] == 0) {
      g.syms[lhs].first_prod = g.prod_count;
    } else {
      g.prods[g.last_prod[lhs] - 1].next = g.prod_count;
    }
    g.last_prod[lhs] = g.prod_count;
  }

  constexpr int new_helper() noexcept {
    const int s = g.add_symbol(numbered_name{"__h", helper_count++}.view());
    g.syms[s].defined = true;
    g.syms[s].splice = true;
    return s;
  }

  /// A group that reads the same as an older one, and keeps the same of it, is
  /// that one. Otherwise a parser would have to know in which of them it is,
  /// before it has read what comes behind.
  constexpr int shared(int rule) noexcept {
    for (int p = g.syms[rule].first_prod; g.ok && p != 0;
         p = g.prods[p - 1].next) {
      const cprod &one = g.prods[p - 1];
      for (int i = one.rhs_off; i < one.rhs_off + one.rhs_len; ++i) {
        const int part = 2 * g.rhs_pool[i] + (g.rhs_dropped[i] ? 3 : 2);
        groups.add(g.rhs_pool[i] == rule ? 0 : part);
      }
      groups.add(~one.nones);
    }
    const int count = groups.count;
    const int row = g.ok ? groups.finish() : count;
    if (row == count) {
      g.group_of_row[row] = rule;
      return rule;
    }
    forget(rule);
    return g.group_of_row[row];
  }
  /// Takes back the newest rule.
  constexpr void forget(int rule) noexcept {
    --helper_count;
    g.sym_count = rule;
    g.prod_count = g.syms[rule].first_prod - 1;
    g.rhs_count = g.prods[g.prod_count].rhs_off;
    g.pool_count = g.syms[rule].name_off;
    g.last_prod[rule] = 0;
  }

  /// Puts the names of terminals into the place of all texts and regexes in
  /// some alternatives, and makes the rules of their templates. lark gives
  /// numbers to those without a name from the innermost ones to the outermost
  /// ones, and there from the left to the right. So this lists them from the
  /// outside to the inside and from the right to the left, and then goes back.
  constexpr void name_patterns(int first, int end) noexcept {
    g.part_count = 0;
    for (int i = end; i > first; --i) {
      add_part({g.alts[i - 1].root, g.alts[i - 1].alias_off >= 0});
    }
    for (int i = 0; i < g.part_count && g.ok; ++i) {
      list_inside(g.parts[i].sym, g.parts[i].dropped);
    }
    for (int i = g.part_count; i > 0 && g.ok; --i) {
      name_pattern(g.parts[i - 1].sym);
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
    int from = g.part_count;
    for (int c = n.child; c >= 0; c = g.nodes[c].sib) {
      const pk kind = g.nodes[c].kind;
      if (kind != pk::rref && kind != pk::tref && kind != pk::param) {
        add_part({c, n.kind != pk::alt});
      }
    }
    for (int to = g.part_count - 1; from < to; ++from, --to) {
      const cpart other = g.parts[from];
      g.parts[from] = g.parts[to];
      g.parts[to] = other;
    }
  }

  constexpr void name_pattern(int node) noexcept {
    const pk kind = g.nodes[node].kind;
    if (kind == pk::use) {
      (void)rule_of(node);
    } else if (kind == pk::str || kind == pk::rx) {
      const bool is_kept = kind == pk::rx || g.syms[current_rule].bang;
      g.nodes[node].a = g.terminal_for(node);
      g.nodes[node].kind = pk::tref;
      g.nodes[node].flags = is_kept ? kept : dropped;
    }
  }

  /// Adds the parts that one node stands for.
  constexpr void lower(int node, int depth) noexcept {
    if (!g.ok) {
      return;
    }
    if (depth > g.max_depth) {
      g.fail("ctparsing: rule body too deeply nested");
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
      if (g.syms[n.a].is_template()) {
        g.fail("ctparsing: a rule with parameters needs arguments",
               g.name_of(n.a));
      }
      return add_part({n.a, false});
    case pk::use:
      return add_part({rule_of(node), false});
    case pk::param:
      return lower(argument(n.a), depth);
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

  /// Whether the token of a terminal is left out of the tree. A !rule keeps
  /// all.
  constexpr bool is_dropped(const cnode &n) const noexcept {
    return !g.syms[current_rule].bang &&
           (n.flags == dropped ||
            (n.flags == by_name && g.name_of(n.a)[0] == '_'));
  }

  /// A group is a rule of its own, whose children go to the rule around it.
  constexpr void lower_group(int node, int depth) noexcept {
    const bool is_loop =
        g.nodes[node].kind == pk::rep && g.nodes[node].b == none;
    const bool can_be_empty =
        g.nodes[node].kind == pk::rep && g.nodes[node].a == 0;
    const int rule = new_helper();
    const int begin = g.part_count;
    if (is_loop) {
      add_part({rule, false}); // read it once more
    }
    for (int c = g.nodes[node].child; c >= 0; c = g.nodes[c].sib) {
      lower(c, depth + 1);
      add_prod(rule, begin);
      if (is_loop && !can_be_empty) {
        add_prod(rule, begin + 1);
      }
      g.part_count = begin;
    }
    if (can_be_empty) {
      const bool has_nones = (g.nodes[node].flags & leaves_none) != 0;
      const int nones = has_nones && g.ok ? most_children(node) : 0;
      if (nones == too_many) {
        g.fail("ctparsing: an optional part [...] has too many parts");
      }
      add_prod(rule, begin, -1, 0, nones);
    }
    add_part({shared(rule), false});
  }

  static constexpr int too_many = 4096;

  /// How many children a part leaves in the tree of its rule. lark counts a
  /// loop as none, and takes the longest one of some alternatives.
  constexpr int most_children(int node) noexcept {
    const cnode &n = g.nodes[node];
    if (n.kind == pk::param) {
      return most_children(argument(n.a));
    }
    if (n.kind == pk::rref || n.kind == pk::use) {
      return g.syms[n.kind == pk::use ? rule_of(node) : n.a].inlined ? 0 : 1;
    }
    if (n.kind == pk::tref) {
      return is_dropped(n) ? 0 : 1;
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

  /// x~2..4 becomes x x (x (x)?)?, which can be read in one way only.
  constexpr void lower_repeat(int node, int depth) noexcept {
    const int low = g.nodes[node].a;
    const int high = g.nodes[node].b;
    const int begin = g.part_count;
    lower(g.nodes[node].child, depth + 1);
    const int end = g.part_count;
    for (int copy = low; copy < high && g.ok; ++copy) {
      const int maybe = new_helper(); // from the innermost one to the outermost
      add_prod(maybe, begin);
      add_prod(maybe, g.part_count);
      g.part_count = end;
      add_part({shared(maybe), false});
    }
    const int rest = high > low ? g.parts[end].sym : none;
    g.part_count = begin;
    for (int copy = 0; copy < low && g.ok; ++copy) {
      for (int i = begin; i < end; ++i) {
        add_part(g.parts[i]);
      }
    }
    if (rest != none) {
      add_part({rest, false});
    }
  }
};

} // namespace ctparsing::detail

#endif
