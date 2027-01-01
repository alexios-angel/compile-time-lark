#ifndef CTPARSING__PROGRAM_MAKER__HPP
#define CTPARSING__PROGRAM_MAKER__HPP

#include "grammar_tables.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// Makes a program (program.hpp) of the nodes of each terminal.
//
// lark makes one regex of a terminal, and Python takes the first way in which
// that matches. So the order of alternatives matters. Those of a regex stay as
// they are, but lark sorts those of a terminal: the longest ones come first.

namespace ctparsing::detail {

/// A row of parts, and what is known about what it takes.
struct piece {
  int first = none; ///< the first part, or none when there is nothing to do
  int last = none;
  int least = 0; ///< how many characters it takes
  int most = 0;  ///< or none, when there is no limit
  int value = 0; ///< how long the regex is that lark makes of it
  int regex = 0; ///< the same with its flags
  int flag_count = 0;
  ascii_set begins{};         ///< the characters it can begin with
  bool begins_beyond = false; ///< whether there are others beyond ASCII
  bool is_open = false;       ///< a regex with a | that nothing encloses
};

/// Adds two limits.
constexpr int add_limits(int one, int other) noexcept {
  constexpr int most = 0x3FFFFFFF;
  return one == none || other == none ? none
         : one > most - other         ? most
                                      : one + other;
}

/// Multiplies a limit with the rounds of a loop.
constexpr int multiply_limits(int one, int rounds) noexcept {
  constexpr int most = 0x3FFFFFFF;
  return one == 0 || rounds == 0         ? 0
         : one == none || rounds == none ? none
         : one > most / rounds           ? most
                                         : one * rounds;
}

/// What a piece takes that is one of two others.
constexpr piece one_of_two(piece one, const piece &other) noexcept {
  one.least = one.least < other.least ? one.least : other.least;
  const bool is_endless = one.most == none || other.most == none;
  one.most = is_endless ? none : one.most > other.most ? one.most : other.most;
  one.begins.add(other.begins);
  one.begins_beyond = one.begins_beyond || other.begins_beyond;
  one.regex += other.regex;
  return one;
}

struct program_maker {
  static constexpr int max_depth = 100;

  grammar_tables &g;
  int terminal = 0;
  int depth = 0;
  int loops = 0;            ///< those of the terminal without a limit
  int groups = 0;           ///< those of the terminal that parts ask for
  int groups_before = none; ///< how many of them other regexes have, or none
                            ///< when no part of this one asks for a group
  int group_least[static_cast<std::size_t>(most_groups) + 1]{};
  int group_most[static_cast<std::size_t>(most_groups) + 1]{};

  /// Makes a program for each terminal that the rules or %ignore use.
  constexpr void make() noexcept {
    for (int i = 0; i < g.rhs_count && g.ok; ++i) {
      if (g.rhs_pool[i] >= 0) {
        make_once(g.rhs_pool[i]);
      }
    }
    for (int i = 0; i < g.sym_count && g.ok; ++i) {
      if (g.syms[i].ignored) {
        make_once(i);
        g.ignored[g.ignored_count++] = i;
      }
    }
  }

private:
  constexpr void make_once(int symbol) noexcept {
    csym &made = g.syms[symbol];
    if (!made.terminal || made.program != none) {
      return;
    }
    const cnode &all = g.nodes[g.unwrapped(made.pattern)];
    if (all.kind == pk::str) {
      made.lit_off = all.a;
      made.lit_len = all.b;
    }
    make_program(symbol);
  }

  constexpr void make_program(int symbol) noexcept {
    terminal = symbol;
    loops = 0;
    groups = 0;
    const piece all = make_piece(g.syms[symbol].pattern, 0);
    if (all.least == 0) {
      g.fail("ctparsing: the empty text matches the terminal",
             g.name_of(symbol));
    }
    const int root = enclose(all, op::whole, groups, loops);
    g.syms[symbol].program = root;
    g.syms[symbol].begins = all.begins;
    g.syms[symbol].begins_beyond = all.begins_beyond;
  }

  // Parts

  constexpr int add_part(op kind, int a = 0, int b = 0, int traits = 0,
                         int modes = 0) noexcept {
    if (g.code_count >= g.most.code_count) {
      g.fail("ctparsing: the terminals are too large");
      return 0;
    }
    const int self = g.code_count++;
    g.code[self] = {kind,
                    static_cast<std::uint8_t>(traits),
                    static_cast<std::uint8_t>(modes),
                    a,
                    b,
                    ~self,
                    ~self};
    return self;
  }

  constexpr int enclose(const piece &inside, op kind, int a = 0, int b = 0,
                        int traits = 0, int modes = 0) noexcept {
    const int self = add_part(kind, a, b, traits, modes);
    if (inside.first != none) {
      g.code[self].first = inside.first;
      g.code[inside.last].next = ~self;
    }
    return self;
  }

  /// A piece that takes nothing.
  static constexpr piece only(int part) noexcept {
    piece made{};
    made.first = part;
    made.last = part;
    return made;
  }

  constexpr void append(piece &all, const piece &more) noexcept {
    if (all.least == 0) { // so what comes behind can be the first
      all.begins.add(more.begins);
      all.begins_beyond = all.begins_beyond || more.begins_beyond;
    }
    all.least = add_limits(all.least, more.least);
    all.most = add_limits(all.most, more.most);
    all.regex += more.regex;
    if (all.first == none) {
      all.first = more.first;
      all.last = more.last;
    } else if (more.first != none && !merge(all.last, more.first)) {
      g.code[all.last].next = more.first;
      all.last = more.last;
    }
  }

  /// Makes one text of two, if the second one is the newest part.
  constexpr bool merge(int one, int newest) noexcept {
    part &before = g.code[one];
    const part &behind_it = g.code[newest];
    if (newest != g.code_count - 1 || before.kind != op::text ||
        behind_it.kind != op::text || before.modes != behind_it.modes ||
        before.a + before.b != behind_it.a) {
      return false;
    }
    before.b += behind_it.b;
    --g.code_count;
    return true;
  }

  // Nodes

  constexpr piece make_piece(int node, int modes) noexcept {
    if (++depth > max_depth) {
      g.fail(
          "ctparsing: terminal pattern too deep (recursive terminals are not "
          "supported)");
    }
    const piece made = g.ok ? make_kind(node, modes) : piece{};
    --depth;
    return made;
  }

  constexpr piece make_kind(int node, int modes) noexcept {
    const cnode &n = g.nodes[node];
    switch (n.kind) {
    case pk::seq:
      return make_row(node, modes);
    case pk::alt:
    case pk::either:
      return make_choice(node, modes);
    case pk::rep:
      return make_loop(node, modes);
    case pk::str:
      return make_text(node);
    case pk::chr:
      return make_character(n.a, modes);
    case pk::range:
    case pk::set:
    case pk::cls:
    case pk::dot:
      return make_set(node, modes);
    case pk::tref:
      return make_reference(n.a);
    case pk::rref:
    case pk::use:
      g.fail("ctparsing: rule reference inside a terminal");
      return {};
    default:
      return make_regex_kind(node, modes);
    }
  }

  /// The same for what only regexes have.
  constexpr piece make_regex_kind(int node, int modes) noexcept {
    const cnode &n = g.nodes[node];
    switch (n.kind) {
    case pk::rx:
      return make_regex(node);
    case pk::mode:
      return make_piece(n.child, (modes & ~n.b) | n.a);
    case pk::group:
      return make_group(node, modes);
    case pk::atomic: {
      piece made = make_piece(n.child, modes);
      made.first = enclose(made, op::atomic);
      made.last = made.first;
      return made;
    }
    case pk::look:
      return make_look(node, modes);
    case pk::test:
      return make_test(node, modes);
    case pk::again:
      return make_again(groups_before + n.a, modes);
    default:
      return only(add_part(static_cast<op>(n.a), 0, 0, n.flags, modes));
    }
  }

  /// lark writes the regexes of a row one after the other, and so it takes
  /// /a|b/ "c" for a|bc. That is refused here, because nobody means it.
  constexpr piece make_row(int node, int modes) noexcept {
    const int first = g.nodes[node].child;
    if (first >= 0 && g.nodes[first].sib < 0) {
      return make_piece(first, modes);
    }
    piece all{};
    for (int child = first; child >= 0 && g.ok; child = g.nodes[child].sib) {
      const piece one = make_piece(child, modes);
      append(all, one);
      if (one.is_open) {
        g.fail(
            "ctparsing: a regex with | needs (?:...) around it when something "
            "stands beside it, in",
            g.name_of(terminal));
      }
    }
    all.value = all.regex;
    return all;
  }

  /// lark puts the alternative that can be the longest first, then the one that
  /// has to be the longest, then the one with the longest regex.
  constexpr piece make_choice(int node, int modes) noexcept {
    const bool is_sorted = g.nodes[node].kind == pk::alt;
    const int begin = g.option_count;
    piece all{};
    for (int child = g.nodes[node].child; child >= 0 && g.ok;
         child = g.nodes[child].sib) {
      const piece one = make_piece(child, modes);
      all = g.option_count == begin ? one : one_of_two(all, one);
      add_option(one, is_sorted ? begin : g.option_count);
    }
    const int self = add_part(op::either);
    for (int i = begin; i < g.option_count; ++i) {
      part &branch = g.code[g.options[i].branch];
      branch.a = self;
      branch.next = i + 1 < g.option_count ? g.options[i + 1].branch : ~self;
    }
    if (g.option_count > begin) {
      g.code[self].first = g.options[begin].branch;
    }
    all.first = self;
    all.last = self;
    all.regex += g.option_count - begin + 3; // for (?:|)
    all.value = all.regex;
    all.flag_count = 0;
    all.is_open = false;
    g.option_count = begin;
    return all;
  }

  /// Adds an alternative behind all from `begin` on that come before it.
  constexpr void add_option(const piece &one, int begin) noexcept {
    const int branch = enclose(one, op::branch);
    if (g.option_count >= g.most.option_count) {
      g.fail("ctparsing: the terminals have too many alternatives");
      return;
    }
    int at = g.option_count++;
    for (; at > begin && comes_before(one, g.options[at - 1]); --at) {
      g.options[at] = g.options[at - 1];
    }
    g.options[at] = {branch, one.most, one.least, one.value};
  }

  static constexpr bool comes_before(const piece &one,
                                     const coption &other) noexcept {
    if (one.most != other.most) {
      return one.most == none || (other.most != none && one.most > other.most);
    }
    if (one.least != other.least) {
      return one.least > other.least;
    }
    return one.value > other.value;
  }

  constexpr piece make_loop(int node, int modes) noexcept {
    const int low = g.nodes[node].a;
    const int high = g.nodes[node].b;
    piece made = make_piece(g.nodes[node].child, modes);
    if (made.first == none || !g.ok) {
      return made;
    }
    made = as_set(made);
    const bool is_simple =
        made.first == made.last && g.code[made.first].kind == op::one_of;
    const int traits = g.nodes[node].flags | (is_simple ? simple : 0);
    if (high == none && ++loops > most_loops) {
      g.fail("ctparsing: a terminal has too many loops", g.name_of(terminal));
    }
    made.first = enclose(made, op::loop, low,
                         high == none ? ~(loops - 1) : high, traits);
    made.last = made.first;
    if ((traits & (possessive | simple)) == possessive) {
      made.first = enclose(made, op::atomic);
      made.last = made.first;
    }
    made.is_open = false;
    made.least = multiply_limits(made.least, low);
    made.most = multiply_limits(made.most, high);
    made.value = made.regex + 4 + letters_of_loop(low, high); // for (?:)
    made.regex = made.value + 5 * made.flag_count;
    return made;
  }

  /// How long the quantifier is that lark writes.
  static constexpr int letters_of_loop(int low, int high) noexcept {
    if (high == none || (low == 0 && high == 1)) {
      return 1;
    }
    int letters = 3; // for {1}
    for (int digits = low; digits > 9; digits /= 10) {
      ++letters;
    }
    if (low != high) {
      letters += 2;
      for (int digits = high; digits > 9; digits /= 10) {
        ++letters;
      }
    }
    return letters;
  }

  /// A text of one character becomes a set, because loops over sets are fast.
  constexpr piece as_set(piece made) noexcept {
    const part &one = g.code[made.first];
    if (one.kind != op::text || made.first != made.last || made.most != 1 ||
        made.first != g.code_count - 1) {
      return made;
    }
    const int code = read_character(g.pool_view(one.a, one.b), 0).code;
    const int modes = one.modes;
    --g.code_count;
    begin_set();
    add_item(code, code);
    const piece set = end_set(false, modes);
    made.first = set.first;
    made.last = set.last;
    return made;
  }

  /// Another terminal is part of this one.
  constexpr piece make_reference(int symbol) noexcept {
    if (g.syms[symbol].pattern < 0) {
      g.fail("ctparsing: reference to an undefined terminal",
             g.name_of(symbol));
      return {};
    }
    return make_piece(g.syms[symbol].pattern, 0);
  }

  // Texts

  /// The modes that say which letters are the same.
  static constexpr int case_of(int modes) noexcept {
    return (modes & folds) != 0 ? modes & (folds | only_ascii) : 0;
  }

  /// Lets a piece begin with a character, and with those that are the same.
  static constexpr void begin_with(piece &made, int code,
                                   bool any_case) noexcept {
    int one = code;
    do {
      made.begins.add(one, one);
      made.begins_beyond = made.begins_beyond || one >= 0x80;
      one = next_case(one);
    } while (any_case && one != code);
  }

  constexpr piece make_text(int node) noexcept {
    const cnode &n = g.nodes[node];
    const std::string_view text = g.pool_view(n.a, n.b);
    piece made = only(add_part(op::text, n.a, n.b, 0, n.flags));
    for (int at = 0; at < n.b; ++made.least) {
      const character c = read_character(text, at);
      at += c.size;
      // Python's re.escape() puts a backslash before these.
      constexpr std::string_view special = "()[]{}?*+-|^$\\.&~# \t\n\r\v\f";
      made.regex += c.code < 0x80 && special.find(static_cast<char>(c.code)) !=
                                         std::string_view::npos
                        ? 2
                        : 1;
    }
    begin_with(made, read_character(text, 0).code, n.flags != 0);
    made.most = made.least;
    made.value = made.least;
    made.flag_count = n.flags != 0 ? 1 : 0;
    made.regex += 5 * made.flag_count;
    return made;
  }

  /// A character of a regex, which goes to the text before it, if there is one.
  constexpr piece make_character(int code, int modes) noexcept {
    const int from = g.pool_count;
    g.pool_add_character(code);
    piece made =
        only(add_part(op::text, from, g.pool_count - from, 0, case_of(modes)));
    begin_with(made, code, (modes & folds) != 0);
    made.least = 1;
    made.most = 1;
    return made;
  }

  // Sets

  constexpr void begin_set() noexcept {
    if (g.set_count >= g.most.set_count) {
      g.fail("ctparsing: the terminals have too many sets");
      g.set_count = 0;
    }
    g.set_items[g.set_count] = g.item_count;
  }

  constexpr void add_item(int low, int high) noexcept {
    if (g.item_count >= g.most.item_count) {
      g.fail("ctparsing: the sets of the terminals are too large");
      return;
    }
    g.item_low[g.item_count] = low;
    g.item_high[g.item_count++] = high;
  }

  constexpr ascii_set ascii_of_item(int item) const noexcept {
    const int low = g.item_low[item];
    const int high = g.item_high[item];
    ascii_set found{};
    if (low >= 0) {
      found.add(low, high);
      return found;
    }
    found =
        ascii_of(static_cast<char_class>(-low), (high & class_only_ascii) != 0);
    if ((high & class_negative) != 0) {
      found.invert();
    }
    return found;
  }

  /// Ends a set that has all items since it began, or none of them.
  constexpr piece end_set(bool is_negative, int modes) noexcept {
    const int self = g.set_count++;
    const bool any_case = (modes & folds) != 0;
    const bool is_wide = case_of(modes) == folds;
    g.set_items[self + 1] = g.item_count;
    g.set_negative[self] = is_negative;
    ascii_set &ascii = g.set_ascii[self];
    bool goes_beyond = is_negative || any_case;
    for (int i = g.set_items[self]; i < g.item_count; ++i) {
      ascii.add(ascii_of_item(i));
      goes_beyond = goes_beyond || g.item_low[i] < 0 || g.item_high[i] >= 0x80;
    }
    if (any_case) {
      ascii.fold();
    }
    if (is_wide) {
      fold_beyond_ascii(self);
    }
    if (is_negative) {
      ascii.invert();
    }
    piece made = only(add_part(op::one_of, self, 0, 0, is_wide ? folds : 0));
    made.begins = ascii;
    made.begins_beyond = goes_beyond;
    made.least = 1;
    made.most = 1;
    made.value = 5; // for [a-z]
    made.regex = 5;
    return made;
  }

  /// Four letters beyond ASCII are the same as some of ASCII but for the case.
  constexpr void fold_beyond_ascii(int self) noexcept {
    for (int item = g.set_items[self]; item < g.item_count; ++item) {
      for (const int letter : {0x130, 0x131, 0x17F, 0x212A}) {
        fold_if_in(self, item, letter);
      }
    }
  }

  /// A class has a low end below 0, and no other case.
  constexpr void fold_if_in(int self, int item, int letter) noexcept {
    const int low = g.item_low[item];
    if (low < 0 || letter < low || letter > g.item_high[item]) {
      return;
    }
    for (int i = next_case(letter); i != letter; i = next_case(i)) {
      g.set_ascii[self].add(i, i);
    }
  }

  constexpr piece make_set(int node, int modes) noexcept {
    const cnode &n = g.nodes[node];
    begin_set();
    bool is_negative = false;
    if (n.kind == pk::dot) {
      is_negative = true;
      if ((modes & dot_all) == 0) {
        add_item('\n', '\n');
      }
    } else if (n.kind == pk::set) {
      is_negative = (n.flags & negative) != 0;
      for (int child = n.child; child >= 0; child = g.nodes[child].sib) {
        add_node(child, modes);
      }
    } else {
      add_node(node, modes);
    }
    return end_set(is_negative, modes);
  }

  constexpr void add_node(int node, int modes) noexcept {
    const cnode &n = g.nodes[node];
    if (n.kind == pk::cls) {
      add_item(-n.a, ((n.flags & negative) != 0 ? class_negative : 0) |
                         ((modes & only_ascii) != 0 ? class_only_ascii : 0));
    } else {
      add_item(n.a, n.kind == pk::range ? n.b : n.a);
    }
  }

  // Regexes

  constexpr piece make_regex(int node) noexcept {
    const regex_text &one = g.regexes[g.nodes[node].a];
    if (one.asks && groups + one.groups > most_groups) {
      g.fail("ctparsing: a terminal has too many groups");
      return {};
    }
    groups_before = one.asks ? groups : none;
    piece made = make_piece(g.nodes[node].child, one.flags);
    groups += one.asks ? one.groups : 0;
    made.value = one.length != 0 ? one.length
                                 : letters_of(g.pool_view(one.from, one.size));
    made.flag_count = 0;
    for (int left = one.flags; left != 0; left &= left - 1) {
      ++made.flag_count;
    }
    made.regex = made.value + 5 * made.flag_count;
    made.is_open =
        one.flags == 0 && g.nodes[g.nodes[node].child].kind == pk::either;
    return made;
  }

  static constexpr int letters_of(std::string_view text) noexcept {
    int letters = 0;
    for (int at = 0; at < static_cast<int>(text.size()); ++letters) {
      at += read_character(text, at).size;
    }
    return letters;
  }

  constexpr piece make_group(int node, int modes) noexcept {
    const int number = groups_before + g.nodes[node].a;
    const bool is_kept = groups_before != none;
    piece made = make_piece(g.nodes[node].child, modes);
    if (is_kept) {
      group_least[number] = made.least;
      group_most[number] = made.most;
      made.first = enclose(made, op::group, number);
      made.last = made.first;
    }
    return made;
  }

  constexpr piece make_again(int number, int modes) noexcept {
    piece made = only(add_part(op::again, number, 0, 0, case_of(modes)));
    made.least = group_least[number];
    made.most = group_most[number];
    made.begins.invert();
    made.begins_beyond = true;
    return made;
  }

  constexpr piece make_look(int node, int modes) noexcept {
    const int flags = g.nodes[node].flags;
    piece inside = make_piece(g.nodes[node].child, modes);
    if ((flags & behind) != 0) {
      if (inside.least != inside.most) {
        g.fail("ctparsing: a look at what comes before needs a fixed length");
      }
      piece all = only(add_part(op::back, inside.least));
      append(all, inside);
      inside = all;
    }
    return only(enclose(inside, op::look, 0, 0, flags));
  }

  constexpr piece make_test(int node, int modes) noexcept {
    const int number = groups_before + g.nodes[node].a;
    const int first = g.nodes[node].child;
    const int second = g.nodes[first].sib;
    piece all = make_piece(first, modes);
    const int yes = enclose(all, op::branch);
    const piece other = second >= 0 ? make_piece(second, modes) : piece{};
    const int no = second >= 0 ? enclose(other, op::branch) : none;
    const int self = add_part(op::test, number);
    g.code[self].first = yes;
    g.code[yes].a = self;
    g.code[yes].next = no != none ? no : ~self;
    if (no != none) {
      g.code[no].a = self;
      g.code[no].next = ~self;
    }
    all = one_of_two(all, other);
    all.first = self;
    all.last = self;
    return all;
  }
};

} // namespace ctparsing::detail

#endif
