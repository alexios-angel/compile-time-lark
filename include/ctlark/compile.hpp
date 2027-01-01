#ifndef CTLARK__COMPILE__HPP
#define CTLARK__COMPILE__HPP

#include "ast.hpp"
#include "grammar.hpp"
#include "names.hpp"
#include "program_maker.hpp"
#include "reader.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#endif

// Lowering the nodes of a grammar (reader.hpp) into constexpr tables:
//
//   * symbols (rules and terminals) interned by name; texts and regexes
//     in rule bodies become terminals with the names that lark gives
//     them, unless a terminal with the same pattern is there
//   * quantifiers, groups and alternations inside rule bodies are
//     desugared into synthetic helper rules marked splice, so the
//     productions Earley sees are a plain CFG
//   * every terminal that the rules or %ignore use becomes a program for
//     the machine in machine.hpp (program_maker.hpp)
//
// Everything is plain constexpr evaluation - by the time Earley runs
// (earley.hpp) the grammar is data, not types. Errors set ok=false
// and a static message; the entry points static_assert on ok.

namespace ctlark::detail {

// capacities, derived from the grammar text length
template <std::size_t N> struct climits {
  static constexpr int nodes = static_cast<int>(4 * N + 320);
  static constexpr int pool = static_cast<int>(4 * N + 512);
  static constexpr int syms = static_cast<int>(N + 64);
  static constexpr int ignored = syms;
  static constexpr int alts = static_cast<int>(N + 32);
  static constexpr int prods = static_cast<int>(4 * N + 64);
  static constexpr int rhs = static_cast<int>(8 * N + 128);
  static constexpr int code = static_cast<int>(2 * N + 512);
  static constexpr int sets = static_cast<int>(N + 128);
  static constexpr int items = static_cast<int>(2 * N + 256);
  static constexpr int regexes = static_cast<int>(N / 3 + 64);
  static constexpr int parts = static_cast<int>(N + 256);
  static constexpr int max_depth = 64;
};

/// A symbol in a production.
struct cpart {
  int sym;
  /// Whether its token is left out of the tree.
  bool dropped;
};

struct calt {
  int sym;
  int root;
  int alias_off;
  int alias_len;
};

/// The tables while they are made.
template <std::size_t N> struct grammar_tables : grammar_arrays<climits<N>> {
  using lim = climits<N>;
  using base = grammar_arrays<lim>;
  using base::ignored;
  using base::ignored_count;
  using base::pool;
  using base::pool_count;
  using base::prod_count;
  using base::prods;
  using base::rhs_count;
  using base::rhs_dropped;
  using base::rhs_pool;
  using base::sym_count;
  using base::syms;

  bool ok = true;
  char error[128]{};
  bool text_ok = true;           // is the text a grammar at all?
  std::size_t text_error_at = 0; // if not: where it stops being one,
  const char *text_error = "";   // and why

  cnode nodes[static_cast<std::size_t>(lim::nodes)]{};
  int node_count = 0;

  calt alts[static_cast<std::size_t>(lim::alts)]{};
  int alt_count = 0;

  /// For each rule: 1 + its last production.
  int last_prod[static_cast<std::size_t>(lim::syms)]{};

  regex_text regexes[static_cast<std::size_t>(lim::regexes)]{};
  int regex_count = 0;

  int ignore_count = 0; // the %ignore statements
  int anon_count = 0;
  int helper_count = 0;

  // --- error handling

  constexpr void fail(std::string_view msg) noexcept {
    if (!ok) {
      return;
    }
    ok = false;
    std::size_t i = 0;
    for (; i < msg.size() && i + 1 < sizeof(error); ++i) {
      error[i] = msg[i];
    }
    error[i] = '\0';
  }
  // the same, naming the offending symbol: "<msg> '<subject>'"
  constexpr void fail(std::string_view msg, std::string_view subject) noexcept {
    if (!ok) {
      return;
    }
    ok = false;
    std::size_t i = 0;
    const auto append = [&](std::string_view s) {
      for (std::size_t k = 0; k < s.size() && i + 1 < sizeof(error); ++k) {
        error[i++] = s[k];
      }
    };
    append(msg);
    append(" '");
    append(subject);
    append("'");
    error[i] = '\0';
  }
  constexpr std::string_view error_view() const noexcept {
    std::size_t n = 0;
    while (n < sizeof(error) && error[n] != '\0') {
      ++n;
    }
    return std::string_view{error, n};
  }

  // --- pools

  constexpr int pool_add(std::string_view s) noexcept {
    if (pool_count + static_cast<int>(s.size()) > lim::pool) {
      fail("ctlark: grammar too large (string pool)");
      return 0;
    }
    const int off = pool_count;
    for (const char c : s) {
      pool[static_cast<std::size_t>(pool_count++)] = c;
    }
    return off;
  }
  constexpr void pool_push(char c) noexcept {
    if (pool_count >= lim::pool) {
      fail("ctlark: grammar too large (string pool)");
      return;
    }
    pool[pool_count++] = c;
  }
  /// Adds a character as UTF-8. A byte that isn't UTF-8 is a character, too.
  constexpr void pool_add_character(int letter) noexcept {
    if (letter >= 0xDC80 && letter <= 0xDCFF) {
      pool_push(static_cast<char>(letter - 0xDC00));
      return;
    }
    const int size = letter < 0x80      ? 1
                     : letter < 0x800   ? 2
                     : letter < 0x10000 ? 3
                                        : 4;
    constexpr int marks[]{0, 0, 0xC0, 0xE0, 0xF0};
    int shift = 6 * (size - 1);
    pool_push(static_cast<char>(marks[size] | letter >> shift));
    while (shift > 0) {
      shift -= 6;
      pool_push(static_cast<char>(0x80 | (letter >> shift & 0x3F)));
    }
  }
  constexpr std::string_view pool_view(int off, int len) const noexcept {
    return std::string_view{pool + off, static_cast<std::size_t>(len)};
  }
  constexpr std::string_view name_of(int sym) const noexcept {
    return pool_view(syms[sym].name_off, syms[sym].name_len);
  }

  // --- what the reader calls

  constexpr int add(pk kind, int a = 0, int b = 0, int flags = 0) noexcept {
    if (node_count >= lim::nodes) {
      fail("ctlark: grammar too large (node pool)");
      return 0;
    }
    nodes[node_count] = {kind, static_cast<std::uint8_t>(flags), a, b, -1, -1};
    return node_count++;
  }
  constexpr int link(int parent, int last, int child) noexcept {
    if (!ok) {
      return child;
    }
    if (last < 0) {
      nodes[parent].child = child;
    } else {
      nodes[last].sib = child;
    }
    return child;
  }
  constexpr int add_regex(const regex_text &one) noexcept {
    if (regex_count >= lim::regexes) {
      fail("ctlark: grammar too large (regexes)");
      return 0;
    }
    regexes[regex_count] = one;
    return regex_count++;
  }
  constexpr int intern(std::string_view name, bool terminal) noexcept {
    for (int i = 0; i < sym_count; ++i) {
      if (syms[i].terminal == terminal && name_of(i) == name) {
        return i;
      }
    }
    if (sym_count >= lim::syms) {
      fail("ctlark: grammar too large (symbols)");
      return 0;
    }
    csym s{};
    s.name_off = pool_add(name);
    s.name_len = static_cast<int>(name.size());
    s.terminal = terminal;
    s.lit_off = -1;
    s.pattern = -1;
    s.program = -1;
    s.inlined = !terminal && !name.empty() && name[0] == '_';
    syms[sym_count] = s;
    return sym_count++;
  }
  constexpr int add_ref(std::string_view name, bool terminal) noexcept {
    return add(terminal ? pk::tref : pk::rref, intern(name, terminal));
  }
  constexpr int def_rule(std::string_view name, bool bang, bool cond,
                         int prio) noexcept {
    const int s = intern(name, false);
    if (syms[s].defined) {
      fail("ctlark: duplicate rule definition", name);
    }
    syms[s].defined = true;
    syms[s].bang = bang;
    syms[s].cond = cond;
    syms[s].prio = prio;
    return s;
  }
  constexpr void def_term(std::string_view name, int prio,
                          int pattern) noexcept {
    const int s = intern(name, true);
    if (syms[s].defined) {
      fail("ctlark: duplicate terminal definition", name);
    }
    syms[s].defined = true;
    syms[s].prio = prio;
    syms[s].pattern = pattern;
  }
  constexpr void add_alternative(int sym, int root,
                                 std::string_view alias) noexcept {
    if (alt_count >= lim::alts) {
      fail("ctlark: grammar too large (alternatives)");
      return;
    }
    const int aoff = alias.empty() ? -1 : pool_add(alias);
    alts[alt_count++] = calt{sym, root, aoff, static_cast<int>(alias.size())};
  }
  /// Adds an alternative to the pattern of a terminal. Gives the new pattern.
  constexpr int add_way(int pattern, int more) noexcept {
    if (pattern == none || !ok) {
      return more;
    }
    if (nodes[pattern].kind != pk::alt) {
      const int all = add(pk::alt);
      link(all, none, pattern);
      nodes[all].b = pattern; // the last one
      pattern = all;
    }
    nodes[pattern].b = link(pattern, nodes[pattern].b, more);
    return pattern;
  }

  /// Ignores a terminal, or a pattern without a name.
  constexpr void add_ignore(int pattern) noexcept {
    const int number = ignore_count++;
    const int first = nodes[pattern].child;
    const bool is_name = nodes[pattern].kind == pk::seq && first >= 0 &&
                         nodes[first].kind == pk::tref && nodes[first].sib < 0;
    const int symbol =
        is_name ? nodes[first].a
                : define(numbered_name{"__IGNORE_", number}.view(), pattern);
    syms[symbol].ignored = true;
  }

  /// Importing the same terminal twice is fine.
  constexpr void def_import(std::string_view alias, int root) noexcept {
    const int s = intern(alias, true);
    if (syms[s].defined &&
        !(syms[s].imported &&
          is_same_pattern(unwrapped(syms[s].pattern), unwrapped(root)))) {
      fail("ctlark: duplicate terminal definition (%import)", alias);
      return;
    }
    syms[s].defined = true;
    syms[s].imported = true;
    syms[s].pattern = root;
  }

  // --- lowering rule bodies to productions

  // The symbols of the productions that are being made. Those of a group come
  // after those of the rule around it. They are members, because Visual Studio
  // takes a reference to a local variable of another call of lower() for the
  // variable of the same name in this one.
  cpart parts[static_cast<std::size_t>(lim::parts)]{};
  int part_count = 0;
  int current_rule = 0; ///< whose productions these are

  constexpr void add_part(cpart one) noexcept {
    if (part_count >= lim::parts) {
      fail("ctlark: rule alternative too long");
      return;
    }
    parts[part_count++] = one;
  }

  /// Makes a production of the parts from `begin` on.
  constexpr void add_prod(int lhs, int begin, int alias_off = -1,
                          int alias_len = 0, int nones = 0) noexcept {
    const int len = part_count - begin;
    if (prod_count >= lim::prods || rhs_count + len >= lim::rhs) {
      fail("ctlark: grammar too large (productions)");
      return;
    }
    const int off = rhs_count;
    for (int i = begin; i < part_count; ++i) {
      rhs_pool[rhs_count] = parts[i].sym;
      rhs_dropped[rhs_count++] = parts[i].dropped;
    }
    rhs_pool[rhs_count++] = ~prod_count;
    prods[prod_count++] = cprod{lhs, off, len, alias_off, alias_len, nones, 0};
    if (last_prod[lhs] == 0) {
      syms[lhs].first_prod = prod_count;
    } else {
      prods[last_prod[lhs] - 1].next = prod_count;
    }
    last_prod[lhs] = prod_count;
  }

  constexpr int new_helper() noexcept {
    const int s = intern(numbered_name{"__h", helper_count++}.view(), false);
    syms[s].defined = true;
    syms[s].splice = true;
    return s;
  }

  // --- terminals for the patterns in rules

  /// The pattern that a node stands for, without what is around it: a row of
  /// one part, and the names of terminals.
  constexpr int unwrapped(int node) const noexcept {
    for (int steps = 0; steps < lim::max_depth; ++steps) {
      const cnode &n = nodes[node];
      if (n.kind == pk::seq && n.child >= 0 && nodes[n.child].sib < 0) {
        node = n.child;
      } else if (n.kind == pk::tref && syms[n.a].pattern >= 0) {
        node = syms[n.a].pattern;
      } else {
        break;
      }
    }
    return node;
  }

  /// Whether lark takes two patterns for the same one: two texts or two
  /// regexes, with the same characters and flags.
  constexpr bool is_same_pattern(int one, int other) const noexcept {
    const cnode &a = nodes[one];
    const cnode &b = nodes[other];
    if (a.kind != b.kind || (a.kind != pk::str && a.kind != pk::rx)) {
      return false;
    }
    const regex_text x = written(a);
    const regex_text y = written(b);
    return x.flags == y.flags && x.length == y.length &&
           pool_view(x.from, x.size) == pool_view(y.from, y.size);
  }
  constexpr regex_text written(const cnode &n) const noexcept {
    return n.kind == pk::rx ? regexes[n.a]
                            : regex_text{n.a, n.b, n.flags, 0, false, 0};
  }

  /// Puts the names of terminals into the place of all texts and regexes in a
  /// rule, whose alternatives begin with `first`. lark gives numbers to those
  /// without a name from the innermost ones to the outermost ones, and there
  /// from the left to the right. So this lists them from the outside to the
  /// inside and from the right to the left, and then goes back.
  constexpr void name_patterns(int first) noexcept {
    int end = first;
    while (end < alt_count && alts[end].sym == alts[first].sym) {
      ++end;
    }
    part_count = 0;
    for (int i = end; i > first; --i) {
      add_part({alts[i - 1].root, alts[i - 1].alias_off >= 0});
    }
    for (int i = 0; i < part_count && ok; ++i) {
      list_inside(parts[i].sym, parts[i].dropped);
    }
    for (int i = part_count; i > 0 && ok; --i) {
      name_pattern(parts[i - 1].sym);
    }
  }

  /// Lists what is inside of a part, from the right to the left. lark has one
  /// more level in a group and below an alias. Such a part comes once more.
  constexpr void list_inside(int node, bool comes_once_more) noexcept {
    const cnode &n = nodes[node];
    if (n.kind == pk::seq && comes_once_more) {
      return add_part({node, false});
    }
    if (n.kind == pk::str || n.kind == pk::rx) {
      return;
    }
    int from = part_count;
    for (int c = n.child; c >= 0; c = nodes[c].sib) {
      if (nodes[c].kind != pk::rref && nodes[c].kind != pk::tref) {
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
    const pk kind = nodes[node].kind;
    if (kind == pk::str || kind == pk::rx) {
      nodes[node].a = terminal_for(node);
      nodes[node].kind = pk::tref;
      nodes[node].flags = kind == pk::str ? by_text : by_regex;
    }
  }

  /// The terminal for a pattern in a rule. That is the last one that is defined
  /// as the same pattern, or else a new one.
  constexpr int terminal_for(int node) noexcept {
    int found = none;
    for (int i = 0; i < sym_count; ++i) {
      const int pattern = syms[i].pattern;
      if (syms[i].terminal && pattern >= 0 &&
          (found == none || pattern > syms[found].pattern) &&
          is_same_pattern(unwrapped(pattern), node)) {
        found = i;
      }
    }
    if (found != none) {
      return found;
    }
    const int pattern = add(pk::str);
    nodes[pattern] = nodes[node];
    return define(name_for(pattern), pattern);
  }

  constexpr int define(std::string_view name, int pattern) noexcept {
    const int s = intern(name, true);
    syms[s].defined = true;
    syms[s].pattern = pattern;
    syms[s].keyword = nodes[unwrapped(pattern)].kind == pk::str;
    return s;
  }

  /// The name that lark gives to a pattern in a rule.
  constexpr std::string_view name_for(int node) noexcept {
    std::string_view name{};
    if (nodes[node].kind == pk::str) {
      const auto text = pool_view(nodes[node].a, nodes[node].b);
      name = name_of_sign(text);
      if (name.empty() && is_word(text)) {
        name = upper(text);
      }
    }
    if (!name.empty() && !is_taken(name)) {
      return name;
    }
    const numbered_name other{"__ANON_", anon_count++};
    return pool_view(pool_add(other.view()), static_cast<int>(other.size));
  }

  /// A word in upper case, in the pool.
  constexpr std::string_view upper(std::string_view text) noexcept {
    const int from = pool_add(text);
    for (int i = from; i < pool_count; ++i) {
      pool[i] =
          is_lower(pool[i]) ? static_cast<char>(pool[i] - 'a' + 'A') : pool[i];
    }
    return pool_view(from, pool_count - from);
  }

  constexpr bool is_taken(std::string_view name) const noexcept {
    for (int i = 0; i < sym_count; ++i) {
      if (name_of(i) == name) {
        return true;
      }
    }
    return false;
  }

  /// Adds the parts that one node stands for.
  constexpr void lower(int node, int depth) noexcept {
    if (!ok) {
      return;
    }
    if (depth > lim::max_depth) {
      fail("ctlark: rule body too deeply nested");
      return;
    }
    const cnode &n = nodes[node];
    switch (n.kind) {
    case pk::seq:
      for (int c = n.child; c >= 0; c = nodes[c].sib) {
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
    return n.flags == by_text || (n.flags == by_name && name_of(n.a)[0] == '_');
  }

  /// A group is a rule of its own, whose children go to the rule around it.
  constexpr void lower_group(int node, int depth) noexcept {
    const bool is_loop = nodes[node].kind == pk::rep && nodes[node].b == none;
    const bool can_be_empty = nodes[node].kind == pk::rep && nodes[node].a == 0;
    const int rule = new_helper();
    const int begin = part_count;
    if (is_loop) {
      add_part({rule, false}); // read it once more
    }
    for (int c = nodes[node].child; c >= 0; c = nodes[c].sib) {
      lower(c, depth + 1);
      add_prod(rule, begin);
      if (is_loop && !can_be_empty) {
        add_prod(rule, begin + 1);
      }
      part_count = begin;
    }
    if (can_be_empty) {
      const bool has_nones = (nodes[node].flags & leaves_none) != 0;
      const int nones = has_nones && ok ? most_children(node) : 0;
      if (nones == too_many) {
        fail("ctlark: an optional part [...] has too many parts");
      }
      add_prod(rule, begin, -1, 0, nones);
    }
    add_part({rule, false});
  }

  static constexpr int too_many = 4096;

  /// How many children a part leaves in the tree of its rule. lark counts a
  /// loop as none, and takes the longest one of some alternatives.
  constexpr int most_children(int node) const noexcept {
    const cnode &n = nodes[node];
    const bool keeps_all = syms[current_rule].bang;
    if (n.kind == pk::rref) {
      return syms[n.a].inlined ? 0 : 1;
    }
    if (n.kind == pk::tref) {
      return keeps_all || !is_dropped(n) ? 1 : 0;
    }
    int count = 0;
    for (int c = n.child; c >= 0; c = nodes[c].sib) {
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
    const int low = nodes[node].a;
    const int high = nodes[node].b;
    const int begin = part_count;
    lower(nodes[node].child, depth + 1);
    const int end = part_count;
    int maybe = 0;
    if (high > low) {
      maybe = new_helper();
      add_prod(maybe, begin);
      add_prod(maybe, end);
    }
    part_count = begin;
    for (int copy = 0; copy < low && ok; ++copy) {
      for (int i = begin; i < end; ++i) {
        add_part(parts[i]);
      }
    }
    for (int copy = low; copy < high && ok; ++copy) {
      add_part({maybe, false});
    }
  }

  // --- programs of the terminals

  constexpr void make_programs() noexcept {
    bool used[static_cast<std::size_t>(lim::syms)]{};
    for (int i = 0; i < rhs_count; ++i) {
      if (rhs_pool[i] >= 0) {
        used[rhs_pool[i]] = true;
      }
    }
    program_maker<grammar_tables> maker{*this};
    for (int s = 0; s < sym_count && ok; ++s) {
      if (!syms[s].terminal || !(used[s] || syms[s].ignored)) {
        continue;
      }
      const cnode &all = nodes[unwrapped(syms[s].pattern)];
      if (all.kind == pk::str) {
        syms[s].lit_off = all.a;
        syms[s].lit_len = all.b;
      }
      maker.make(s);
      if (syms[s].ignored) {
        ignored[ignored_count++] = s;
      }
    }
  }

  // --- checks

  constexpr void validate() noexcept {
    for (int i = 0; i < sym_count && ok; ++i) {
      if (!syms[i].defined) {
        fail(syms[i].terminal ? "ctlark: reference to an undefined terminal"
                              : "ctlark: reference to an undefined rule",
             name_of(i));
      }
    }
  }

  // --- the driver

  constexpr void finish() noexcept {
    if (!ok) {
      return;
    }
    for (int i = 0; i < alt_count && ok; ++i) {
      if (alts[i].alias_off >= 0 && syms[alts[i].sym].inlined) {
        fail("ctlark: a rule with _ can't have an alias", name_of(alts[i].sym));
      }
      if (i == 0 || alts[i].sym != current_rule) {
        name_patterns(i);
      }
      part_count = 0;
      current_rule = alts[i].sym;
      lower(alts[i].root, 0);
      add_prod(alts[i].sym, 0, alts[i].alias_off, alts[i].alias_len);
    }
    validate();
    make_programs();
  }
};

// build the tables from the text of a grammar
template <std::size_t N>
constexpr auto compile_tables(std::string_view text) noexcept {
  grammar_tables<N> g{};
  reader<grammar_tables<N>> r{{text}, g};
  if (r.read()) {
    g.finish();
  } else {
    g.fail("ctlark: the grammar text is not valid Lark");
    g.text_ok = false;
    g.text_error_at = static_cast<std::size_t>(r.problem_at);
    g.text_error = r.problem;
  }
  return g;
}

} // namespace ctlark::detail

#endif
