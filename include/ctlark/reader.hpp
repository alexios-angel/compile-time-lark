#ifndef CTLARK__READER__HPP
#define CTLARK__READER__HPP

#include "common.hpp"
#include "node.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// Reads the text of a grammar: rules, terminals, %ignore and %import, and
// the regexes in them. An ordinary recursive-descent parser that hands
// what it finds to a builder (grammar_tables in compile.hpp).
//
//   item         !?name.priority: expansions | %ignore ... | %import ...
//   expansions   sequence -> alias | sequence ...   (| may start a line)
//   sequence     atoms, each with *  +  ?  ~ n  or  ~ n..m
//   atom         name  NAME  "text"i  "a".."z"  /regex/flags  (...)  [...]
//
// Comments start with // or #. Not read, so an error: %declare, %override,
// %extend, templates name{...}; in a regex: anchors, lazy and possessive
// quantifiers, back-references, lookbehind and the flag x.

namespace ctlark::detail {

constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
constexpr bool is_lower(char c) noexcept { return c >= 'a' && c <= 'z'; }
constexpr bool is_upper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
constexpr int byte_of(char c) noexcept { return static_cast<unsigned char>(c); }

template <typename Builder> struct reader {
  static constexpr int max_depth = 64;
  static constexpr int max_number = 1000000;

  std::string_view text;
  Builder &b;
  std::size_t at = 0;
  bool ok = true;
  std::size_t error_at = 0; // the first character that fits nowhere
  int depth = 0;

  struct name_type {
    std::string_view view{};
    bool terminal = false;
  };

  enum class defines { rule, terminal, ignore };

  // --- characters

  constexpr bool fail() noexcept {
    if (ok) {
      ok = false;
      error_at = at;
    }
    return false;
  }
  constexpr char peek(std::size_t ahead = 0) const noexcept {
    return at + ahead < text.size() ? text[at + ahead] : '\0';
  }
  constexpr bool take(char c) noexcept {
    if (at == text.size() || text[at] != c) {
      return false;
    }
    ++at;
    return true;
  }
  constexpr bool take(std::string_view word) noexcept {
    if (text.substr(at, word.size()) != word) {
      return false;
    }
    at += word.size();
    return true;
  }
  constexpr bool expect(char c) noexcept { return take(c) || fail(); }

  // --- blanks

  constexpr void skip_spaces() noexcept {
    while (peek() == ' ' || peek() == '\t' || peek() == '\r') {
      ++at;
    }
  }
  constexpr bool at_comment() const noexcept {
    return peek() == '#' || (peek() == '/' && peek(1) == '/');
  }
  constexpr bool at_line_end() const noexcept {
    return at == text.size() || peek() == '\n' || at_comment();
  }
  // spaces, line ends and comments
  constexpr void skip_blank() noexcept {
    while (true) {
      skip_spaces();
      if (at_comment()) {
        while (at < text.size() && text[at] != '\n') {
          ++at;
        }
      }
      if (!take('\n')) {
        return;
      }
    }
  }

  // --- names and numbers

  constexpr name_type name() noexcept {
    const std::size_t from = at;
    while (take('_')) {
    }
    const bool terminal = is_upper(peek());
    if (!terminal && !is_lower(peek())) {
      fail();
      return {};
    }
    while (peek() == '_' || is_digit(peek()) ||
           (terminal ? is_upper(peek()) : is_lower(peek()))) {
      ++at;
    }
    return name_type{text.substr(from, at - from), terminal};
  }
  constexpr int digits() noexcept {
    if (!is_digit(peek())) {
      fail();
    }
    int value = 0;
    while (ok && is_digit(peek())) {
      value = value * 10 + (text[at] - '0');
      if (value > max_number) {
        fail();
      }
      ++at;
    }
    return value;
  }
  constexpr int number() noexcept {
    if (take('-')) {
      return -digits();
    }
    take('+');
    return digits();
  }

  // --- nodes

  constexpr int wrap(pk kind, int child, int first = 0,
                     int second = 0) noexcept {
    const int self = b.add(kind, first, second);
    b.link(self, -1, child);
    return self;
  }
  constexpr bool enter() noexcept { return ++depth <= max_depth || fail(); }

  // --- the file

  // Returns false when the text is not a grammar.
  constexpr bool file() noexcept {
    skip_blank();
    while (ok && at < text.size()) {
      item();
    }
    return ok;
  }

  constexpr void item() noexcept {
    if (take('%')) {
      statement();
      return;
    }
    bool bang = take('!');
    const bool cond = take('?');
    if (cond && !bang) {
      bang = take('!');
    }
    const name_type defined = name();
    if (defined.terminal && (bang || cond)) {
      fail();
    }
    skip_spaces();
    int priority = 0;
    if (take('.')) {
      priority = number();
      skip_spaces();
    }
    if (!ok || !expect(':')) {
      return;
    }
    if (defined.terminal) {
      expansions(defines::terminal, b.def_term(defined.view, priority));
    } else {
      expansions(defines::rule, b.def_rule(defined.view, bang, cond, priority));
    }
  }

  constexpr void statement() noexcept {
    if (take("ignore")) {
      expansions(defines::ignore, -1);
    } else if (take("import")) {
      import();
    } else {
      fail();
    }
  }

  // --- %import

  constexpr void import() noexcept {
    if (peek() != ' ' && peek() != '\t') {
      fail();
    }
    skip_spaces();
    std::string_view library = name().view;
    std::string_view last{};
    bool known = library == "common";
    while (ok && take('.')) {
      if (!last.empty()) {
        known = false;
      }
      last = name().view;
    }
    skip_spaces();
    if (take('(')) {
      known = known && last.empty();
      do {
        skip_spaces();
        last = name().view;
        import_one(known, last, last);
        skip_spaces();
      } while (ok && take(','));
      expect(')');
    } else if (take("->")) {
      skip_spaces();
      import_one(known, last, name().view);
    } else {
      import_one(known, last, last);
    }
    skip_spaces();
    if (!at_line_end()) {
      fail();
    }
    skip_blank();
  }

  constexpr void import_one(bool known, std::string_view terminal,
                            std::string_view alias) noexcept {
    if (!ok) {
      return;
    }
    if (!known || terminal.empty()) {
      b.fail("ctlark: %import supports only common.<NAME>");
      return;
    }
    const std::string_view body = common_body(terminal);
    if (body.empty()) {
      b.fail("ctlark: %import: not a supported common.* terminal", terminal);
      return;
    }
    reader imported{body, b};
    b.def_import(alias, imported.sequence());
  }

  // --- expansions

  // after an alternative: does another one follow?
  constexpr bool another(bool &line_over) noexcept {
    line_over = at_line_end();
    if (line_over) {
      skip_blank();
    }
    return take('|');
  }

  constexpr void expansions(defines what, int symbol) noexcept {
    bool line_over = false;
    do {
      const int root = sequence();
      std::string_view alias{};
      if (take("->")) {
        skip_spaces();
        const name_type renamed = name();
        if (renamed.terminal) {
          fail();
        }
        alias = renamed.view;
        skip_spaces();
      }
      if (!ok) {
        return;
      }
      if (what == defines::rule) {
        b.add_alternative(symbol, root, alias);
      } else if (!alias.empty()) {
        b.fail("ctlark: an alias (->) is only for the alternatives of a rule");
      } else if (what == defines::terminal) {
        b.add_term_alternative(symbol, root);
      } else {
        b.add_ignore(root);
      }
    } while (another(line_over));
    if (!line_over) {
      fail();
    }
  }

  constexpr bool at_atom() const noexcept {
    const char c = peek();
    return c == '"' || c == '(' || c == '[' || c == '_' || is_lower(c) ||
           is_upper(c) || (c == '/' && !at_comment());
  }
  constexpr int sequence() noexcept {
    const int self = b.add(pk::seq);
    int last = -1;
    skip_spaces();
    while (ok && at_atom()) {
      last = b.link(self, last, quantified(atom()));
    }
    return self;
  }

  constexpr int atom() noexcept {
    if (peek() == '"') {
      return literal();
    }
    if (take('/')) {
      return regex();
    }
    if (take('(')) {
      return group(')');
    }
    if (take('[')) {
      return wrap(pk::opt, group(']'));
    }
    const name_type used = name();
    return ok ? b.add_ref(used.view, used.terminal) : 0;
  }

  // what follows an atom, and the spaces up to the next one
  constexpr int quantified(int node) noexcept {
    while (ok) {
      skip_spaces();
      if (take('*')) {
        node = wrap(pk::star, node);
      } else if (take('+')) {
        node = wrap(pk::plus, node);
      } else if (take('?')) {
        node = wrap(pk::opt, node);
      } else if (take('~')) {
        skip_spaces();
        const int low = number();
        int high = low;
        if (take("..")) {
          skip_spaces();
          high = number();
        }
        if (low < 0 || high < low) {
          fail();
        }
        node = wrap(pk::rep, node, low, high);
      } else {
        break;
      }
    }
    return node;
  }

  constexpr int group(char close) noexcept {
    if (!enter()) {
      return 0;
    }
    const int all = b.add(pk::alt);
    int last = -1;
    int count = 0;
    bool line_over = false;
    do {
      last = b.link(all, last, sequence());
      ++count;
    } while (ok && another(line_over));
    expect(close);
    --depth;
    return count == 1 ? last : all;
  }

  // --- "text", "text"i and "a".."z"

  struct span {
    int off = 0;
    int len = 0;
  };

  constexpr span quoted() noexcept {
    expect('"');
    const int from = b.pool_count;
    while (ok && !take('"')) {
      if (at == text.size() || text[at] == '\n') {
        fail();
      } else if (take('\\')) {
        b.pool_push(static_cast<char>(escaped()));
      } else {
        b.pool_push(text[at++]);
      }
    }
    return span{from, b.pool_count - from};
  }

  constexpr int literal() noexcept {
    const span low = quoted();
    const bool ci = take('i');
    if (take("..")) {
      skip_spaces();
      const span high = quoted();
      if (ci || low.len != 1 || high.len != 1 ||
          byte_of(b.pool[low.off]) > byte_of(b.pool[high.off])) {
        fail();
        return 0;
      }
      return b.add(pk::range, byte_of(b.pool[low.off]),
                   byte_of(b.pool[high.off]));
    }
    const int node = b.add(pk::str, low.off, low.len);
    return ci ? wrap(pk::ci, node) : node;
  }

  constexpr int hex_digit() noexcept {
    const char c = peek();
    ++at;
    if (is_digit(c)) {
      return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
      return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
      return c - 'A' + 10;
    }
    --at;
    fail();
    return 0;
  }
  // the character that an escape stands for, after the backslash
  constexpr int escaped() noexcept {
    const char c = peek();
    if (c == '\n' || at == text.size()) {
      fail();
      return 0;
    }
    ++at;
    switch (c) {
    case 'n':
      return 0x0A;
    case 't':
      return 0x09;
    case 'r':
      return 0x0D;
    case 'f':
      return 0x0C;
    case 'v':
      return 0x0B;
    case 'x': {
      const int high = hex_digit();
      return high * 16 + hex_digit();
    }
    default:
      break;
    }
    if (is_digit(c) || is_lower(c) || is_upper(c)) {
      --at;
      fail();
    }
    return byte_of(c);
  }

  // --- /regex/flags

  constexpr int regex() noexcept {
    int node = wrap(pk::rx, regex_alternatives());
    expect('/');
    while (true) {
      if (take('i')) {
        node = wrap(pk::ci, node);
      } else if (take('s')) {
        node = wrap(pk::dotall, node);
      } else if (!take('m') && !take('l') &&
                 !take('u')) { // no effect without anchors
        break;
      }
    }
    if (peek() == 'x') {
      fail();
    }
    return node;
  }

  constexpr int regex_alternatives() noexcept {
    if (!enter()) {
      return 0;
    }
    const int all = b.add(pk::alt);
    int last = -1;
    int count = 0;
    do {
      last = b.link(all, last, regex_sequence());
      ++count;
    } while (ok && take('|'));
    --depth;
    return count == 1 ? last : all;
  }

  constexpr int regex_sequence() noexcept {
    const int self = b.add(pk::seq);
    int last = -1;
    while (ok && at < text.size() && peek() != '/' && peek() != '|' &&
           peek() != ')') {
      last = b.link(self, last, regex_quantified(regex_atom()));
    }
    return self;
  }

  constexpr int regex_atom() noexcept {
    if (take('(')) {
      return regex_group();
    }
    if (take('[')) {
      return regex_class();
    }
    if (take('.')) {
      return b.add(pk::any);
    }
    switch (peek()) {
    case '*':
    case '+':
    case '?':
    case '{':
    case '^':
    case '$':
      fail();
      return 0;
    default:
      return regex_character();
    }
  }

  constexpr int regex_group() noexcept {
    pk look = pk::seq;
    if (take('?')) {
      if (take('=')) {
        look = pk::plook;
      } else if (take('!')) {
        look = pk::nlook;
      } else {
        expect(':');
      }
    }
    const int inner = regex_alternatives();
    expect(')');
    return look == pk::seq ? inner : wrap(look, inner);
  }

  constexpr int regex_quantified(int node) noexcept {
    if (take('*')) {
      node = wrap(pk::star, node);
    } else if (take('+')) {
      node = wrap(pk::plus, node);
    } else if (take('?')) {
      node = wrap(pk::opt, node);
    } else if (take('{')) {
      const int low = digits();
      int high = low;
      if (take(',')) {
        high = peek() == '}' ? -1 : digits();
      }
      if (high >= 0 && high < low) {
        fail();
      }
      expect('}');
      node = wrap(pk::rep, node, low, high);
    } else {
      return node;
    }
    // a second quantifier would make this one lazy or possessive
    if (peek() == '*' || peek() == '+' || peek() == '?' || peek() == '{') {
      fail();
    }
    return node;
  }

  // one character or \w \d \s \W \D \S, in a class or outside
  constexpr int regex_character() noexcept {
    if (at == text.size() || text[at] == '\n') {
      fail();
      return 0;
    }
    if (!take('\\')) {
      return b.add(pk::chr, byte_of(text[at++]));
    }
    if (take('w')) {
      return b.add(pk::cw);
    }
    if (take('d')) {
      return b.add(pk::cd);
    }
    if (take('s')) {
      return b.add(pk::cs);
    }
    if (take('W')) {
      return b.add(pk::cnw);
    }
    if (take('D')) {
      return b.add(pk::cnd);
    }
    if (take('S')) {
      return b.add(pk::cns);
    }
    return b.add(pk::chr, escaped());
  }

  constexpr int regex_class() noexcept {
    const int self = b.add(pk::cls, take('^') ? 1 : 0);
    int last = -1;
    do { // a ] in the first place is a character
      const int low = regex_character();
      if (ok && peek() == '-' && peek(1) != ']') {
        ++at;
        const int high = regex_character();
        cnode &range = b.nodes[low];
        if (range.kind != pk::chr || b.nodes[high].kind != pk::chr ||
            range.a > b.nodes[high].a) {
          fail();
        }
        range.kind = pk::range;
        range.b = b.nodes[high].a;
      }
      last = b.link(self, last, low);
    } while (ok && !take(']'));
    return self;
  }
};

} // namespace ctlark::detail

#endif
