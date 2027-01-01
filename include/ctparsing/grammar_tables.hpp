#ifndef CTPARSING__GRAMMAR_TABLES__HPP
#define CTPARSING__GRAMMAR_TABLES__HPP

#include "ast.hpp"
#include "grammar.hpp"
#include "names.hpp"
#include "unique_rows.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#endif

// The tables of a grammar while they are made, and what is needed only for
// that. reader.hpp adds the symbols and nodes, rule_maker.hpp the productions,
// and program_maker.hpp the programs.
//
// A text or a regex in a rule becomes a terminal with the name that lark gives
// it, unless there is a terminal with the same pattern.

namespace ctparsing::detail {

/// An alternative of a rule.
struct calt {
  int sym;
  int root;
  int alias_off;
  int alias_len;
};

/// A rule with parameters.
struct ctemplate {
  int first_alt;
  int param_count;
};

/// The name of a parameter, in the pool.
struct cparam {
  int name_off;
  int name_len;
};

/// A rule that a template made.
struct cinstance {
  int sym;
  int of;        ///< the symbol of the template
  int arguments; ///< a row of names, one for each parameter
};

/// A symbol in a production.
struct cpart {
  int sym;
  /// Whether its token is left out of the tree.
  bool dropped;
};

/// An alternative in the program of a terminal, and what lark sorts it by.
struct coption {
  int branch;
  int most; ///< how many characters it takes, or none without a limit
  int least;
  int value;
};

/// How many elements all arrays have while the tables are made.
struct work_counts : table_counts {
  int node_count = 0;
  int alt_count = 0;
  int regex_count = 0;
  int template_count = 0;
  int param_count = 0;
  int instance_count = 0;
  int part_count = 0;
  int option_count = 0;
};

/// The memory of these arrays, which belongs to somebody else.
struct grammar_room {
  char *pool;
  csym *syms;
  cprod *prods;
  int *rhs_pool;
  bool *rhs_dropped;
  int *ignored;
  part *code;
  ascii_set *set_ascii;
  bool *set_negative;
  int *set_items;
  int *item_low;
  int *item_high;

  cnode *nodes;
  calt *alts;
  regex_text *regexes;
  ctemplate *templates;
  cparam *params;
  cinstance *instances;
  cpart *parts;     ///< of the productions that are being made
  coption *options; ///< of all choices that are being made
  int *last_prod;   ///< for each rule: 1 + its last production
  rows_room groups; ///< what each group in a rule reads
  int *group_of_row;
};

/// What is wrong with a grammar, if something is.
struct grammar_report {
  bool ok = true;
  char error[128]{};
  bool text_ok = true;           ///< whether the text is a grammar at all
  std::size_t text_error_at = 0; ///< if not: where it stops being one,
  const char *text_error = "";   ///< and why

  /// Keeps the first reason, and the name of what it is about.
  constexpr void fail(std::string_view reason,
                      std::string_view name = {}) noexcept {
    if (!ok) {
      return;
    }
    ok = false;
    std::size_t size = 0;
    for (const std::string_view one :
         {reason, std::string_view{name.empty() ? "" : " '"}, name,
          std::string_view{name.empty() ? "" : "'"}}) {
      for (std::size_t i = 0; i < one.size() && size + 1 < sizeof(error); ++i) {
        error[size++] = one[i];
      }
    }
  }
  constexpr std::string_view error_view() const noexcept { return error; }
};

struct grammar_tables : grammar_room, work_counts, grammar_report {
  static constexpr int max_depth = 64;

  work_counts most; ///< how many elements the arrays have room for

  int first_param = 0;  ///< of the rule that is being read
  int use_count = 0;    ///< of templates
  int ignore_count = 0; ///< the %ignore statements
  int anon_count = 0;

  // --- pools

  constexpr int pool_add(std::string_view s) noexcept {
    if (pool_count + static_cast<int>(s.size()) > most.pool_count) {
      fail("ctparsing: grammar too large (string pool)");
      return 0;
    }
    const int off = pool_count;
    for (const char c : s) {
      pool[pool_count++] = c;
    }
    return off;
  }
  constexpr void pool_push(char c) noexcept {
    if (pool_count >= most.pool_count) {
      fail("ctparsing: grammar too large (string pool)");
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
    if (node_count >= most.node_count) {
      fail("ctparsing: grammar too large (node pool)");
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
    if (regex_count >= most.regex_count) {
      fail("ctparsing: grammar too large (regexes)");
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
    const int s = add_symbol(name);
    syms[s].terminal = terminal;
    syms[s].inlined = !terminal && !name.empty() && name[0] == '_';
    return s;
  }
  /// Adds a symbol without asking whether there is one of that name.
  constexpr int add_symbol(std::string_view name) noexcept {
    if (sym_count >= most.sym_count) {
      fail("ctparsing: grammar too large (symbols)");
      return 0;
    }
    csym s{};
    s.name_off = pool_add(name);
    s.name_len = static_cast<int>(name.size());
    s.lit_off = -1;
    s.pattern = -1;
    s.program = -1;
    syms[sym_count] = s;
    return sym_count++;
  }
  constexpr int add_ref(std::string_view name, bool terminal) noexcept {
    const int param = terminal ? none : find_param(name);
    if (param != none) {
      return add(pk::param, param);
    }
    return add(terminal ? pk::tref : pk::rref, intern(name, terminal));
  }
  /// The arguments become its children.
  constexpr int add_use(std::string_view name) noexcept {
    ++use_count;
    const int param = find_param(name);
    return add(pk::use, param == none ? intern(name, false) : none, param);
  }

  constexpr void forget_params() noexcept { first_param = param_count; }
  constexpr void add_param(std::string_view name) noexcept {
    if (find_param(name) != none) {
      fail("ctparsing: two parameters have the same name", name);
      return;
    }
    params[param_count++] = {pool_add(name), static_cast<int>(name.size())};
  }
  constexpr std::string_view name_of_param(int number) const noexcept {
    return pool_view(params[number].name_off, params[number].name_len);
  }
  /// The number of a parameter of the rule that is being read.
  constexpr int find_param(std::string_view name) const noexcept {
    for (int i = first_param; i < param_count; ++i) {
      if (name_of_param(i) == name) {
        return i - first_param;
      }
    }
    return none;
  }

  constexpr int def_rule(std::string_view name, bool bang, bool cond,
                         int prio) noexcept {
    const int s = intern(name, false);
    if (syms[s].defined) {
      fail("ctparsing: duplicate rule definition", name);
    }
    syms[s].defined = true;
    syms[s].bang = bang;
    syms[s].cond = cond;
    syms[s].prio = prio;
    if (param_count > first_param && ok) {
      syms[s].pattern = template_count;
      templates[template_count++] = {alt_count, param_count - first_param};
    }
    return s;
  }
  constexpr void def_term(std::string_view name, int prio,
                          int pattern) noexcept {
    const int s = intern(name, true);
    if (syms[s].defined) {
      fail("ctparsing: duplicate terminal definition", name);
    }
    syms[s].defined = true;
    syms[s].prio = prio;
    syms[s].pattern = pattern;
  }
  constexpr void add_alternative(int sym, int root,
                                 std::string_view alias) noexcept {
    if (alt_count >= most.alt_count) {
      fail("ctparsing: grammar too large (alternatives)");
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
      fail("ctparsing: duplicate terminal definition (%import)", alias);
      return;
    }
    syms[s].defined = true;
    syms[s].imported = true;
    syms[s].pattern = root;
  }

  // --- terminals for the patterns in rules

  /// The pattern that a node stands for, without what is around it: a row of
  /// one part, and the names of terminals.
  constexpr int unwrapped(int node) const noexcept {
    for (int steps = 0; steps < max_depth; ++steps) {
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

  // --- checks

  constexpr void validate() noexcept {
    for (int i = 0; i < sym_count && ok; ++i) {
      if (!syms[i].defined) {
        fail(syms[i].terminal ? "ctparsing: reference to an undefined terminal"
                              : "ctparsing: reference to an undefined rule",
             name_of(i));
      }
    }
    for (int i = 0; i < param_count && ok; ++i) {
      if (is_taken(name_of_param(i))) {
        fail("ctparsing: a parameter has the name of a rule", name_of_param(i));
      }
    }
    for (int i = 0; i < node_count && use_count > 0 && ok; ++i) {
      if (nodes[i].kind == pk::use && nodes[i].b == none) {
        check_arguments(nodes[i].a, i);
      }
    }
  }

  /// A rule has to get as many arguments as it has parameters.
  constexpr void check_arguments(int rule, int use) noexcept {
    int missing = syms[rule].is_template()
                      ? templates[syms[rule].pattern].param_count
                      : 0;
    for (int c = nodes[use].child; c >= 0; c = nodes[c].sib) {
      --missing;
    }
    if (missing != 0) {
      fail("ctparsing: wrong number of arguments for the rule", name_of(rule));
    }
  }
};

} // namespace ctparsing::detail

#endif
