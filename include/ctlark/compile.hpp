#ifndef CTLARK__COMPILE__HPP
#define CTLARK__COMPILE__HPP

#include "assert.hpp"
#include "node.hpp"
#include "program.hpp"
#include "program_maker.hpp"
#include "reader.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#endif

// Lowering the nodes of a grammar (reader.hpp) into constexpr tables:
//
//   * symbols (rules and terminals) interned by name; string literals
//     in rule bodies become keyword terminals (merged with an existing
//     terminal defined as the same literal), regexes and ranges become
//     anonymous pattern terminals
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
  static constexpr int alts = static_cast<int>(N + 32);
  static constexpr int prods = static_cast<int>(4 * N + 64);
  static constexpr int rhs = static_cast<int>(8 * N + 128);
  static constexpr int code = static_cast<int>(2 * N + 512);
  static constexpr int sets = static_cast<int>(N + 128);
  static constexpr int items = static_cast<int>(2 * N + 256);
  static constexpr int regexes = static_cast<int>(N / 3 + 64);
  static constexpr int ignores = 64;
  static constexpr int parts = static_cast<int>(N + 256);
  static constexpr int max_depth = 64;
};

struct csym {
  int name_off;
  int name_len;
  bool terminal;
  bool defined;
  bool ignored;
  bool keyword; // anonymous string literal from a rule body
  bool anon;    // anonymous pattern terminal
  bool ci;      // keyword literal with the i flag
  int lit_off;  // keyword content, for merging (-1 otherwise)
  int lit_len;
  int prio;
  int pattern;        // terminals: root node id (-1 = not defined)
  bool bang;          // rules: ! keep all tokens
  bool cond;          // rules: ? inline when a single child
  bool inlined;       // rules: name starts with _
  bool splice;        // rules: synthetic helper, always splice children
  int program;        // terminals in use: the root of the program
  ascii_set begins;   // terminals in use: what a match can begin with
  bool begins_beyond; // the same for characters beyond ASCII

  /// Whether a match of this terminal can begin with a byte.
  constexpr bool can_begin(int byte) const noexcept {
    return byte < 0x80 ? begins.has(byte) : begins_beyond;
  }
};

struct calt {
  int sym;
  int root;
  int alias_off;
  int alias_len;
};

struct cprod {
  int lhs;
  int rhs_off;
  int rhs_len;
  int alias_off;
  int alias_len;
  int next; // 1 + the next production of the same rule, 0 for the last
};

// punctuation names for anonymous keyword terminals (lark-style)
constexpr std::string_view punct_name(char c) noexcept {
  switch (c) {
  case '+':
    return "PLUS";
  case '-':
    return "MINUS";
  case '*':
    return "STAR";
  case '/':
    return "SLASH";
  case '\\':
    return "BACKSLASH";
  case '(':
    return "LPAR";
  case ')':
    return "RPAR";
  case '[':
    return "LSQB";
  case ']':
    return "RSQB";
  case '{':
    return "LBRACE";
  case '}':
    return "RBRACE";
  case ',':
    return "COMMA";
  case ';':
    return "SEMICOLON";
  case ':':
    return "COLON";
  case '=':
    return "EQUAL";
  case '.':
    return "DOT";
  case '!':
    return "BANG";
  case '?':
    return "QMARK";
  case '<':
    return "LESSTHAN";
  case '>':
    return "MORETHAN";
  case '|':
    return "VBAR";
  case '&':
    return "AMPERSAND";
  case '^':
    return "CIRCUMFLEX";
  case '%':
    return "PERCENT";
  case '~':
    return "TILDE";
  case '@':
    return "AT";
  case '#':
    return "HASH";
  case '$':
    return "DOLLAR";
  case '"':
    return "DBLQUOTE";
  case '\'':
    return "QUOTE";
  case '`':
    return "BACKQUOTE";
  default:
    return "";
  }
}

template <std::size_t N>
struct grammar_tables
    : programs<climits<N>::code, climits<N>::sets, climits<N>::items> {
  using lim = climits<N>;

  bool ok = true;
  char error[128]{};
  bool text_ok = true;           // is the text a grammar at all?
  std::size_t text_error_at = 0; // if not: where it stops being one,
  const char *text_error = "";   // and why

  cnode nodes[static_cast<std::size_t>(lim::nodes)]{};
  int node_count = 0;

  char pool[static_cast<std::size_t>(lim::pool)]{};
  int pool_count = 0;

  csym syms[static_cast<std::size_t>(lim::syms)]{};
  int sym_count = 0;

  calt alts[static_cast<std::size_t>(lim::alts)]{};
  int alt_count = 0;

  int ignore_roots[static_cast<std::size_t>(lim::ignores)]{};
  int ignore_count = 0;

  cprod prods[static_cast<std::size_t>(lim::prods)]{};
  int prod_count = 0;
  // The symbols of each production, and ~production after the last one.
  int rhs_pool[static_cast<std::size_t>(lim::rhs)]{};
  int rhs_count = 0;
  // For each rule: 1 + its first production, and 1 + its last one.
  int first_prod[static_cast<std::size_t>(lim::syms)]{};
  int last_prod[static_cast<std::size_t>(lim::syms)]{};

  regex_text regexes[static_cast<std::size_t>(lim::regexes)]{};
  int regex_count = 0;

  int ignored[static_cast<std::size_t>(lim::syms)]{};
  int ignored_count = 0;
  int anon_counter = 0;
  int helper_counter = 0;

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
    s.lit_len = 0;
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
  constexpr int def_term(std::string_view name, int prio) noexcept {
    const int s = intern(name, true);
    if (syms[s].defined) {
      fail("ctlark: duplicate terminal definition", name);
    }
    syms[s].defined = true;
    syms[s].prio = prio;
    return s;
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
  constexpr void add_term_alternative(int sym, int root) noexcept {
    if (!ok) {
      return;
    }
    if (syms[sym].pattern < 0) {
      syms[sym].pattern = root;
      return;
    }
    // further alternatives merge under an alt node
    const int existing = syms[sym].pattern;
    if (nodes[existing].kind == pk::alt) {
      int last = nodes[existing].child;
      while (last >= 0 && nodes[last].sib >= 0) {
        last = nodes[last].sib;
      }
      nodes[last].sib = root;
    } else {
      const int a = add(pk::alt);
      if (!ok) {
        return;
      }
      nodes[a].child = existing;
      nodes[existing].sib = root;
      syms[sym].pattern = a;
    }
  }
  constexpr void add_ignore(int root) noexcept {
    if (ignore_count >= lim::ignores) {
      fail("ctlark: too many %ignore statements");
      return;
    }
    ignore_roots[ignore_count++] = root;
  }
  constexpr void def_import(std::string_view alias, int root) noexcept {
    const int s = intern(alias, true);
    if (syms[s].defined) {
      fail("ctlark: duplicate terminal definition (%import)", alias);
      return;
    }
    syms[s].defined = true;
    syms[s].pattern = root;
  }

  // --- lowering rule bodies to productions

  // The symbols of the productions that are being made. Those of a group come
  // after those of the rule around it. They are members, because Visual Studio
  // takes a reference to a local variable of another call of lower() for the
  // variable of the same name in this one.
  int parts[static_cast<std::size_t>(lim::parts)]{};
  int part_count = 0;

  constexpr void add_part(int sym) noexcept {
    if (part_count >= lim::parts) {
      fail("ctlark: rule alternative too long");
      return;
    }
    parts[part_count++] = sym;
  }

  /// Makes a production of the parts from `begin` on.
  constexpr void add_prod(int lhs, int begin, int alias_off = -1,
                          int alias_len = 0) noexcept {
    const int len = part_count - begin;
    if (prod_count >= lim::prods || rhs_count + len >= lim::rhs) {
      fail("ctlark: grammar too large (productions)");
      return;
    }
    const int off = rhs_count;
    for (int i = begin; i < part_count; ++i) {
      rhs_pool[rhs_count++] = parts[i];
    }
    rhs_pool[rhs_count++] = ~prod_count;
    prods[prod_count++] = cprod{lhs, off, len, alias_off, alias_len, 0};
    if (last_prod[lhs] == 0) {
      first_prod[lhs] = prod_count;
    } else {
      prods[last_prod[lhs] - 1].next = prod_count;
    }
    last_prod[lhs] = prod_count;
  }

  constexpr int new_helper() noexcept {
    char name[16]{'_', '_', 'h'};
    int len = 3;
    int v = helper_counter++;
    char digits[8]{};
    int nd = 0;
    do {
      digits[nd++] = static_cast<char>('0' + v % 10);
      v /= 10;
    } while (v > 0);
    while (nd > 0) {
      name[len++] = digits[--nd];
    }
    const int s =
        intern(std::string_view{name, static_cast<std::size_t>(len)}, false);
    syms[s].defined = true;
    syms[s].splice = true;
    return s;
  }

  constexpr int new_anon_pattern(int root) noexcept {
    char name[20]{'_', '_', 'a', 'n', 'o', 'n', '_'};
    int len = 7;
    int v = anon_counter++;
    char digits[8]{};
    int nd = 0;
    do {
      digits[nd++] = static_cast<char>('0' + v % 10);
      v /= 10;
    } while (v > 0);
    while (nd > 0) {
      name[len++] = digits[--nd];
    }
    const int s =
        intern(std::string_view{name, static_cast<std::size_t>(len)}, true);
    syms[s].defined = true;
    syms[s].anon = true;
    syms[s].pattern = root;
    return s;
  }

  // a keyword terminal for a string literal in a rule body; merged
  // with an existing identical keyword, or with a defined terminal
  // whose whole pattern is the same literal
  constexpr int keyword_sym(int str_node) noexcept {
    const bool ci = nodes[str_node].flags != 0;
    const int off = nodes[str_node].a;
    const int len = nodes[str_node].b;
    const std::string_view content = pool_view(off, len);
    for (int i = 0; i < sym_count; ++i) {
      if (!syms[i].terminal) {
        continue;
      }
      if (syms[i].keyword && syms[i].ci == ci &&
          pool_view(syms[i].lit_off, syms[i].lit_len) == content) {
        return i;
      }
      // a user terminal defined as exactly this literal
      if (syms[i].defined && !syms[i].keyword && syms[i].pattern >= 0) {
        int p = syms[i].pattern;
        while (nodes[p].kind == pk::seq && nodes[p].child >= 0 &&
               nodes[nodes[p].child].sib < 0) {
          p = nodes[p].child;
        }
        if (nodes[p].kind == pk::str && (nodes[p].flags != 0) == ci &&
            pool_view(nodes[p].a, nodes[p].b) == content) {
          return i;
        }
      }
    }
    // name it like lark does: IF for word literals, PLUS for + ...
    char name[64]{};
    int nlen = 0;
    bool wordy = !content.empty();
    for (const char c : content) {
      const bool w = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') || c == '_';
      if (!w) {
        wordy = false;
      }
    }
    if (wordy && content.size() < 32 &&
        !(content[0] >= '0' && content[0] <= '9')) {
      for (const char c : content) {
        name[nlen++] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
      }
    } else if (!content.empty() && content.size() * 12 < 60) {
      bool all_punct = true;
      for (const char c : content) {
        if (punct_name(c).empty()) {
          all_punct = false;
        }
      }
      if (all_punct) {
        for (const char c : content) {
          if (nlen > 0) {
            name[nlen++] = '_';
          }
          for (const char pc : punct_name(c)) {
            name[nlen++] = pc;
          }
        }
      }
    }
    if (nlen == 0) {
      return finish_keyword(new_anon_pattern(str_node), str_node, ci);
    }
    // collision with an existing symbol name gets the anon treatment
    for (int i = 0; i < sym_count; ++i) {
      if (syms[i].terminal &&
          name_of(i) ==
              std::string_view{name, static_cast<std::size_t>(nlen)}) {
        return finish_keyword(new_anon_pattern(str_node), str_node, ci);
      }
    }
    const int s =
        intern(std::string_view{name, static_cast<std::size_t>(nlen)}, true);
    syms[s].defined = true;
    syms[s].pattern = str_node;
    return finish_keyword(s, str_node, ci);
  }

  constexpr int finish_keyword(int s, int str_node, bool ci) noexcept {
    syms[s].keyword = true;
    syms[s].ci = ci;
    syms[s].lit_off = nodes[str_node].a;
    syms[s].lit_len = nodes[str_node].b;
    return s;
  }

  // does this subtree contain a rule reference?
  constexpr bool has_rref(int node, int depth = 0) const noexcept {
    if (node < 0 || depth > lim::max_depth) {
      return false;
    }
    if (nodes[node].kind == pk::rref) {
      return true;
    }
    for (int c = nodes[node].child; c >= 0; c = nodes[c].sib) {
      if (has_rref(c, depth + 1)) {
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
    case pk::tref:
      return add_part(n.a);
    case pk::str:
      return add_part(keyword_sym(node));
    case pk::alt:
      return lower_group(node, depth);
    case pk::rep:
      return n.b == none || (n.a == 0 && n.b == 1) ? lower_group(node, depth)
                                                   : lower_repeat(node, depth);
    default:
      return add_part(new_anon_pattern(node));
    }
  }

  /// A group is a rule of its own, whose children go to the rule around it.
  constexpr void lower_group(int node, int depth) noexcept {
    const bool is_loop = nodes[node].kind == pk::rep && nodes[node].b == none;
    const bool can_be_empty = nodes[node].kind == pk::rep && nodes[node].a == 0;
    const int rule = new_helper();
    const int begin = part_count;
    if (is_loop) {
      add_part(rule); // read it once more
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
      add_prod(rule, begin);
    }
    add_part(rule);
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
      add_part(maybe);
    }
  }

  // --- %ignore resolution

  constexpr void resolve_ignores() noexcept {
    for (int i = 0; i < ignore_count && ok; ++i) {
      int root = ignore_roots[i];
      // unwrap single-child seqs
      while (nodes[root].kind == pk::seq && nodes[root].child >= 0 &&
             nodes[nodes[root].child].sib < 0) {
        root = nodes[root].child;
      }
      if (nodes[root].kind == pk::tref) {
        syms[nodes[root].a].ignored = true;
        continue;
      }
      if (has_rref(root)) {
        fail("ctlark: %ignore must be a terminal pattern");
        return;
      }
      if (nodes[root].kind == pk::str) {
        syms[keyword_sym(root)].ignored = true;
      } else {
        syms[new_anon_pattern(root)].ignored = true;
      }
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
      maker.make(s);
      if (syms[s].ignored) {
        ignored[ignored_count++] = s;
      }
    }
  }

  // --- checks

  constexpr void validate() noexcept {
    for (int i = 0; i < sym_count && ok; ++i) {
      if (syms[i].terminal) {
        if (syms[i].pattern < 0) {
          fail("ctlark: reference to an undefined terminal", name_of(i));
        }
      } else {
        if (!syms[i].defined) {
          fail("ctlark: reference to an undefined rule", name_of(i));
        }
      }
    }
  }

  constexpr int find_rule(std::string_view name) const noexcept {
    for (int i = 0; i < sym_count; ++i) {
      if (!syms[i].terminal && name_of(i) == name) {
        return i;
      }
    }
    return -1;
  }

  // --- the driver

  constexpr void finish() noexcept {
    if (!ok) {
      return;
    }
    resolve_ignores();
    const int n_alts = alt_count; // helpers do not add alts
    for (int i = 0; i < n_alts && ok; ++i) {
      part_count = 0;
      lower(alts[i].root, 0);
      add_prod(alts[i].sym, 0, alts[i].alias_off, alts[i].alias_len);
    }
    validate();
    make_programs();
  }

  // should this terminal's tokens be dropped from trees by default?
  constexpr bool filtered(int s) const noexcept {
    return syms[s].keyword || syms[s].anon ||
           (syms[s].name_len > 0 && pool[syms[s].name_off] == '_');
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
