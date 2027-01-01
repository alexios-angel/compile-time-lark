#ifndef CTLARK__READER__HPP
#define CTLARK__READER__HPP

#include "ast.hpp"
#include "common.hpp"
#include "cursor.hpp"
#include "regex_reader.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// Reads the text of a grammar: rules, terminals, %ignore and %import. An
// ordinary recursive-descent parser that hands what it finds to a builder
// (grammar_tables in compile.hpp).
//
//   item         !?name{a, b}.priority: expansions | %ignore ... | %import ...
//   expansions   sequence -> alias | sequence ...   (| may start a line)
//   sequence     atoms, each with *  +  ?  ~ n  or  ~ n..m
//   atom         argument  (...)  [...]
//   argument     name  NAME  name{argument, ...}  "text"i  "a".."z"
//                /regex/flags
//
// Comments start with // or #. Not read, so an error: %declare, %override and
// %extend.

namespace ctlark::detail {

template <typename Builder> struct reader : cursor {
  Builder &b;

  struct name_type {
    std::string_view view{};
    bool terminal = false;
  };

  /// Says whether the text is a grammar.
  constexpr bool read() noexcept {
    skip_blank();
    while (ok() && !ended()) {
      read_item();
    }
    return ok();
  }

private:
  // Blanks

  constexpr void skip_spaces() noexcept {
    while (peek() == ' ' || peek() == '\t' || peek() == '\r') {
      ++at;
    }
  }
  constexpr bool at_comment() const noexcept {
    return peek() == '#' || (peek() == '/' && peek(1) == '/');
  }
  constexpr bool at_line_end() const noexcept {
    return ended() || peek() == '\n' || at_comment();
  }

  /// Goes behind spaces, line ends and comments.
  constexpr void skip_blank() noexcept {
    do {
      skip_spaces();
      const bool is_comment = at_comment();
      while (is_comment && !ended() && peek() != '\n') {
        ++at;
      }
    } while (take('\n'));
  }

  // Names and numbers

  constexpr name_type read_name() noexcept {
    const int from = at;
    take('_');
    const bool terminal = is_upper(peek());
    if (!terminal && !is_lower(peek())) {
      fail(peek() == '_' ? "names that begin with __ are reserved"
                         : "a name is missing here",
           at - from);
      return {};
    }
    while (is_name(peek()) &&
           !(terminal ? is_lower(peek()) : is_upper(peek()))) {
      ++at;
    }
    return {text.substr(static_cast<std::size_t>(from),
                        static_cast<std::size_t>(at - from)),
            terminal};
  }

  constexpr int need_number() noexcept {
    const bool is_below = take('-');
    if (!is_below) {
      take('+');
    }
    const int value = read_number();
    if (value == none) {
      fail("a number is missing here");
    }
    return is_below ? -value : value;
  }

  // Items

  constexpr int wrap(pk kind, int child, int a = 0, int b_of_it = 0) noexcept {
    const int self = b.add(kind, a, b_of_it);
    b.link(self, none, child);
    return self;
  }

  constexpr void read_item() noexcept {
    b.forget_params();
    if (take('%')) {
      read_statement();
      return;
    }
    const int from = at;
    bool bang = take('!');
    const bool cond = take('?');
    bang = bang || (cond && take('!'));
    const name_type defined = read_name();
    if (defined.terminal && (bang || cond)) {
      fail("only a rule can have ! or ?", at - from);
    }
    skip_spaces();
    if (!defined.terminal && take('{')) {
      read_params();
    }
    int priority = 0;
    if (take('.')) {
      priority = need_number();
      skip_spaces();
    }
    if (!need(':', "a : is missing here")) {
      return;
    }
    if (defined.terminal) {
      b.def_term(defined.view, priority, read_pattern());
    } else {
      read_rule(b.def_rule(defined.view, bang, cond, priority));
    }
  }

  /// Reads the parameters of a rule behind a {.
  constexpr void read_params() noexcept {
    const int from = at - 1;
    do {
      skip_spaces();
      const name_type param = read_name();
      if (param.terminal) {
        fail("a parameter is written like a rule, in lower case",
             static_cast<int>(param.view.size()));
      }
      b.add_param(param.view);
      skip_spaces();
    } while (ok() && take(','));
    close('}', from);
    skip_spaces();
  }

  constexpr void read_statement() noexcept {
    if (take("ignore")) {
      b.add_ignore(read_pattern());
    } else if (take("import")) {
      read_import();
    } else {
      fail("only %ignore and %import are supported", 1);
    }
  }

  // %import

  constexpr void read_import() noexcept {
    if (peek() != ' ' && peek() != '\t') {
      fail("a space is missing behind %import");
    }
    skip_spaces();
    std::string_view library = read_name().view;
    std::string_view last{};
    bool known = library == "common";
    while (ok() && take('.')) {
      known = known && last.empty();
      last = read_name().view;
    }
    skip_spaces();
    const int from = at;
    if (take('(')) {
      known = known && last.empty();
      do {
        skip_spaces();
        last = read_name().view;
        import_one(known, last, last);
        skip_spaces();
      } while (ok() && take(','));
      close(')', from);
    } else if (take("->")) {
      skip_spaces();
      import_one(known, last, read_name().view);
    } else {
      import_one(known, last, last);
    }
    skip_spaces();
    if (!at_line_end()) {
      fail("the line has to end here");
    }
    skip_blank();
  }

  constexpr void import_one(bool known, std::string_view terminal,
                            std::string_view alias) noexcept {
    if (!ok()) {
      return;
    }
    if (!known || terminal.empty()) {
      b.fail("ctlark: %import supports only common.<NAME>");
      return;
    }
    const common_terminal found = find_common(terminal);
    if (found.body.empty()) {
      b.fail("ctlark: %import: not a supported common.* terminal", terminal);
      return;
    }
    reader imported{{found.body}, b};
    const int root = imported.read_sequence();
    if (ok()) {
      b.regexes[b.nodes[b.unwrapped(root)].a].length = found.length;
      b.def_import(alias, root);
    }
  }

  // Expansions

  /// Whether another alternative follows, maybe in the next line.
  constexpr bool take_or(bool &line_over) noexcept {
    line_over = at_line_end();
    if (line_over) {
      skip_blank();
    }
    return take('|');
  }

  constexpr void read_rule(int symbol) noexcept {
    bool line_over = false;
    do {
      const int root = read_sequence();
      const std::string_view alias = read_alias();
      if (ok()) {
        b.add_alternative(symbol, root, alias);
      }
    } while (take_or(line_over));
    if (!line_over) {
      fail("this fits nowhere");
    }
  }

  /// Reads the alternatives of a terminal, or of what to ignore.
  constexpr int read_pattern() noexcept {
    bool line_over = false;
    int all = none;
    do {
      all = b.add_way(all, read_sequence());
      if (!read_alias().empty()) {
        b.fail("ctlark: an alias (->) is only for the alternatives of a rule");
      }
    } while (take_or(line_over));
    if (!line_over) {
      fail("this fits nowhere");
    }
    return all;
  }

  constexpr std::string_view read_alias() noexcept {
    if (!take("->")) {
      return {};
    }
    skip_spaces();
    const name_type alias = read_name();
    if (alias.terminal) {
      fail("an alias is written like a rule, in lower case",
           static_cast<int>(alias.view.size()));
    }
    skip_spaces();
    return alias.view;
  }

  constexpr bool at_argument() const noexcept {
    const char c = peek();
    return c == '"' || c == '_' || is_lower(c) || is_upper(c) ||
           (c == '/' && !at_comment());
  }
  constexpr bool at_atom() const noexcept {
    return peek() == '(' || peek() == '[' || at_argument();
  }

  constexpr int read_sequence() noexcept {
    const int self = b.add(pk::seq);
    int last = none;
    skip_spaces();
    while (ok() && at_atom()) {
      last = b.link(self, last, read_quantified(read_atom()));
    }
    return self;
  }

  constexpr int read_atom() noexcept {
    if (take('(')) {
      return read_group(')');
    }
    if (take('[')) {
      const int self = b.add(pk::rep, 0, 1, leaves_none);
      b.link(self, none, read_group(']'));
      return self;
    }
    return read_argument();
  }

  /// Reads what can stand for a parameter: a name, a text or a regex.
  constexpr int read_argument() noexcept {
    if (peek() == '"') {
      return read_literal();
    }
    if (take('/')) {
      return read_regex();
    }
    const name_type used = read_name();
    skip_spaces();
    if (!used.terminal && take('{')) {
      return read_use(used.view);
    }
    return ok() ? b.add_ref(used.view, used.terminal) : 0;
  }

  /// Reads the arguments of a template behind a {.
  constexpr int read_use(std::string_view name) noexcept {
    const int from = at - 1;
    if (!enter()) {
      return 0;
    }
    const int self = b.add_use(name);
    int last = none;
    do {
      skip_spaces();
      if (!at_argument()) {
        fail("an argument is a name, a text or a regex");
        return 0;
      }
      last = b.link(self, last, read_argument());
      skip_spaces();
    } while (ok() && take(','));
    close('}', from);
    --depth;
    return self;
  }

  /// Reads what follows an atom, and the spaces up to the next one.
  constexpr int read_quantified(int node) noexcept {
    skip_spaces();
    if (take('*')) {
      node = wrap(pk::rep, node, 0, none);
    } else if (take('+')) {
      node = wrap(pk::rep, node, 1, none);
    } else if (take('?')) {
      if (is_lower(peek())) { // lark takes this for the begin of a rule
        fail("a space is missing behind this ?", 1);
      }
      node = wrap(pk::rep, node, 0, 1);
    } else if (take('~')) {
      node = read_counted(node);
    }
    skip_spaces();
    return node;
  }

  /// Reads n or n..m behind a ~.
  constexpr int read_counted(int node) noexcept {
    skip_spaces();
    const int from = at;
    const int low = need_number();
    int high = low;
    if (take("..")) {
      skip_spaces();
      high = need_number();
    }
    if (low < 0 || high < low) {
      fail("this is no range from a lower to a higher number", at - from);
    }
    return wrap(pk::rep, node, low, high);
  }

  /// Reads the alternatives behind a ( or a [.
  constexpr int read_group(char last_of_it) noexcept {
    const int from = at - 1;
    if (!enter()) {
      return 0;
    }
    const int all = b.add(pk::alt);
    int last = none;
    int count = 0;
    bool line_over = false;
    do {
      last = b.link(all, last, read_sequence());
      ++count;
    } while (ok() && take_or(line_over));
    if (line_over || ended()) {
      fail("this is never closed", at - from);
    }
    need(last_of_it, "this fits nowhere");
    --depth;
    return count == 1 ? last : all;
  }

  // Texts and regexes

  /// The characters between two quotation marks. They go to the pool.
  struct quoted {
    int from;
    int count;
    int last; ///< the last character
  };

  constexpr quoted read_quoted() noexcept {
    const int from = at;
    quoted made{b.pool_count, 0, 0};
    need('"', "a \" is missing here");
    while (ok() && !take('"')) {
      character c = next();
      if (ended() || peek() == '\n') {
        fail("this is never closed", at - from);
      }
      if (c.code == '\\' && c.size == 1 &&
          (peek(1) == '\\' || peek(1) == '"')) {
        c = {peek(1), 2};
      }
      at += c.size;
      b.pool_add_character(c.code);
      made.last = c.code;
      ++made.count;
    }
    if (made.count == 0) {
      fail("a text can't be empty", 2);
    }
    return made;
  }

  /// Reads "text", "text"i or "a".."z".
  constexpr int read_literal() noexcept {
    const int from = at;
    const quoted low = read_quoted();
    const int size = b.pool_count - low.from;
    const bool any_case = take('i');
    if (!take("..")) {
      return b.add(pk::str, low.from, size, any_case ? folds : 0);
    }
    skip_spaces();
    const quoted high = read_quoted();
    if (any_case || low.count != 1 || high.count != 1 || low.last > high.last) {
      fail("this is no range from a lower to a higher character", at - from);
    }
    return make_range(low.last, high.last);
  }

  /// lark makes the regex [a-z] of "a".."z".
  constexpr int make_range(int low, int high) noexcept {
    const int from = b.pool_count;
    b.pool_push('[');
    b.pool_add_character(low);
    b.pool_push('-');
    b.pool_add_character(high);
    b.pool_push(']');
    return wrap(pk::rx, b.add(pk::range, low, high),
                b.add_regex({from, b.pool_count - from, 0, 0, false, 0}));
  }

  /// Reads a regex behind its first slash. It ends at the first slash that has
  /// no backslash before it.
  constexpr int read_regex() noexcept {
    const int from = at;
    const int in_pool = b.pool_count;
    bool has_lines = false;
    while (ok() && !ended() && peek() != '/') {
      has_lines = has_lines || peek() == '\n';
      copy_evaluated();
    }
    close('/', from - 1);
    const int size = b.pool_count - in_pool;
    const int flags = read_flags();
    if (has_lines && (flags & verbose) == 0) {
      fail("only a regex with the flag x can have more than one line",
           at - from + 1);
    }
    regex_reader<Builder> inside{
        {b.pool_view(in_pool, size)}, b, (flags & verbose) != 0};
    const int all = ok() ? inside.read() : 0;
    if (!inside.ok()) {
      at = from;
      while (b.pool_count - in_pool - size < inside.problem_at && b.ok) {
        copy_evaluated(); // up to the same place
      }
      fail(inside.problem);
    }
    return wrap(
        pk::rx, all,
        b.add_regex({in_pool, size, flags, inside.groups, inside.asks, 0}));
  }

  /// Reads a character of a regex, or an escape, and adds what lark makes of it
  /// to the pool.
  constexpr void copy_evaluated() noexcept {
    character c = next();
    at += c.size;
    if (c.code == '\\' && c.size == 1) {
      if (peek() != '"') {
        b.pool_push('\\');
      }
      c = read_character(text, at);
      at += c.size;
    }
    if (c.size > 0) {
      b.pool_add_character(c.code);
    }
  }

  constexpr int read_flags() noexcept {
    int flags = 0;
    for (; peek() != 'a' && flag_of(peek()) != none; ++at) {
      flags |= flag_of(peek());
    }
    if (peek() == 'l') {
      fail("Python takes the flag l only for bytes");
    }
    return flags;
  }
};

} // namespace ctlark::detail

#endif
