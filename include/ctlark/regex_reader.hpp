#ifndef CTLARK__REGEX_READER__HPP
#define CTLARK__REGEX_READER__HPP

#include "cursor.hpp"
#include "node.hpp"
#include "program.hpp"

// Reads a regex of a grammar into the nodes of node.hpp. The syntax is that of
// Python's re, because lark gives its regexes to that. The text is what is left
// once lark has evaluated \n, \x41 and their like. An ordinary
// recursive-descent parser:
//
//   alternatives   sequence | sequence | ...
//   sequence       atoms, each with *  +  ?  {n}  {n,}  {,m}  or  {n,m},
//                  and behind that a ? or a +
//   atom           .  ^  $  \d  [a-z]  (...)  (?...)  or a character

namespace ctlark::detail {

/// How often something can come. A high of none stands for no limit.
struct counts {
  bool found;
  int low;
  int high;
};

/// Builder makes the nodes.
template <typename Builder> struct regex_reader : cursor {
  Builder &b;
  bool spaced = false; ///< flag x: white space and comments mean nothing
  int groups = 0;      ///< how many there are so far
  bool asks = false;   ///< whether something asks for a group
  int most_tested = 0; ///< the last group that a condition asks for
  int tested_at = 0;   ///< and where it does

  // For each group, its name and whether it has ended.
  int name_at[static_cast<std::size_t>(most_groups) + 1]{};
  int name_size[static_cast<std::size_t>(most_groups) + 1]{};
  bool closed[static_cast<std::size_t>(most_groups) + 1]{};

  constexpr int read() noexcept {
    const int all = read_alternatives();
    if (!ended()) {
      fail("this ) has no (");
    }
    if (most_tested > groups) {
      fail(no_such_group, at - tested_at);
    }
    return all;
  }

private:
  static constexpr const char *no_such_group = "there is no such group";
  static constexpr const char *nothing_to_repeat =
      "there is nothing to repeat here";

  constexpr int wrap(pk kind, int child, int a = 0, int b_of_it = 0,
                     int flags = 0) noexcept {
    const int self = b.add(kind, a, b_of_it, flags);
    b.link(self, none, child);
    return self;
  }

  constexpr int read_alternatives() noexcept {
    int last = read_sequence();
    if (peek() != '|') {
      return last;
    }
    const int all = b.add(pk::either);
    b.link(all, none, last);
    while (ok() && take('|')) {
      last = b.link(all, last, read_sequence());
    }
    return all;
  }

  constexpr int read_sequence() noexcept {
    const int self = b.add(pk::seq);
    int last = none;
    skip_nothing();
    while (ok() && !ended() && peek() != '|' && peek() != ')') {
      last = b.link(self, last, read_quantified(read_atom()));
      skip_nothing();
    }
    return self;
  }

  /// Goes behind comments, and with the flag x, behind white space.
  constexpr void skip_nothing() noexcept {
    while (ok()) {
      const int from = at;
      if (take("(?#")) {
        skip_to(')');
        close(')', from);
      } else if (spaced && peek() == '#') {
        skip_to('\n');
      } else if (spaced &&
                 (peek() == ' ' || (peek() >= '\t' && peek() <= '\r'))) {
        ++at;
      } else {
        return;
      }
    }
  }
  constexpr void skip_to(char last) noexcept {
    while (!ended() && peek() != last) {
      ++at;
    }
  }

  // Quantifiers

  constexpr int read_quantified(int node) noexcept {
    skip_nothing();
    const int from = at;
    const counts many = read_counts();
    if (!ok() || !many.found) {
      return node;
    }
    if (b.nodes[node].kind == pk::place) {
      fail(nothing_to_repeat, at - from);
    }
    const int how = take('?') ? lazy : take('+') ? possessive : 0;
    return wrap(pk::rep, node, many.low, many.high, how);
  }

  constexpr counts read_counts() noexcept {
    switch (peek()) {
    case '{':
      return read_braces();
    case '*':
      ++at;
      return {true, 0, none};
    case '+':
      ++at;
      return {true, 1, none};
    case '?':
      ++at;
      return {true, 0, 1};
    default:
      return {false, 0, 0};
    }
  }

  /// Reads {n}, {n,}, {,m} or {n,m}. Other braces are only text.
  constexpr counts read_braces() noexcept {
    const int from = at++;
    const int low = read_number();
    const bool has_comma = take(',');
    const int high = has_comma ? read_number() : low;
    if ((low == none && !has_comma) || !take('}')) {
      at = from;
      return {false, 0, 0};
    }
    if (high != none && high < low) {
      fail("the second number is less than the first one", at - from);
    }
    return {true, low == none ? 0 : low, high};
  }

  // Atoms

  constexpr int read_atom() noexcept {
    const character c = read_character(text, at);
    at += c.size;
    switch (c.code) {
    case '\\':
      return read_escape();
    case '[':
      return read_set();
    case '(':
      return read_group();
    case '.':
      return b.add(pk::dot);
    case '^':
      return add_place(op::line_begin);
    case '$':
      return add_place(op::line_end);
    case '*':
    case '+':
    case '?':
      fail(nothing_to_repeat, 1);
      return 0;
    case '{': {
      const int from = --at;
      if (read_counts().found) {
        fail(nothing_to_repeat, at - from);
      }
      ++at;
      break;
    }
    default:
      break;
    }
    return b.add(pk::chr, c.code);
  }

  constexpr int add_place(op which, int flags = 0) noexcept {
    return b.add(pk::place, static_cast<int>(which), 0, flags);
  }

  /// The class that the letter of an escape names, or 0.
  static constexpr int class_of(char letter) noexcept {
    switch (letter) {
    case 'w':
    case 'W':
      return word;
    case 'd':
    case 'D':
      return digit;
    case 's':
    case 'S':
      return space;
    default:
      return 0;
    }
  }

  /// Reads \d and its like. Gives none when there is something else.
  constexpr int read_class() noexcept {
    const char letter = peek();
    const int which = class_of(letter);
    if (which == 0) {
      return none;
    }
    ++at;
    return b.add(pk::cls, which, 0, is_upper(letter) ? negative : 0);
  }

  /// Reads what is behind a backslash.
  constexpr int read_escape() noexcept {
    const int found = read_class();
    if (found != none) {
      return found;
    }
    const char letter = peek();
    if (letter >= '1' && letter <= '9') {
      return read_reference();
    }
    switch (letter) {
    case 'A':
      ++at;
      return add_place(op::text_begin);
    case 'Z':
    case 'z':
      ++at;
      return add_place(op::text_end);
    case 'b':
      ++at;
      return add_place(op::word_edge);
    case 'B':
      ++at;
      return add_place(op::word_edge, negative);
    default:
      return b.add(pk::chr, read_escaped());
    }
  }

  /// Reads the rest of an escape that stands for one character.
  constexpr int read_escaped() noexcept {
    if (ended()) {
      fail("something is missing behind the \\");
      return 0;
    }
    if (peek() >= '0' && peek() <= '7') {
      return read_octal();
    }
    --at;
    const character same = next(); // \n, \x41 and their like
    if (same.size > 1) {
      at += same.size;
      return same.code;
    }
    ++at;
    const character c = read_character(text, at);
    at += c.size;
    if (c.code == 'a' || c.code == 'v') {
      return c.code == 'a' ? 0x07 : 0x0B;
    }
    if (c.code < 0x80 && c.code != '_' && is_name(static_cast<char>(c.code))) {
      fail("there is no such escape", 2);
    }
    return c.code;
  }

  /// Reads up to three digits.
  constexpr int read_octal() noexcept {
    const int from = at - 1;
    int code = 0;
    for (int i = 0; i < 3 && peek() >= '0' && peek() <= '7'; ++i) {
      code = code * 8 + (peek() - '0');
      ++at;
    }
    if (code > 0xFF) {
      fail("this is not the number of a character", at - from);
    }
    return code;
  }

  /// Reads \1 and its like, or a character that three digits stand for.
  constexpr int read_reference() noexcept {
    const auto is_octal = [](char c) { return c >= '0' && c <= '7'; };
    if (is_octal(peek()) && is_octal(peek(1)) && is_octal(peek(2))) {
      return b.add(pk::chr, read_octal());
    }
    const int from = at - 1;
    int number = peek() - '0';
    ++at;
    if (is_digit(peek())) {
      number = number * 10 + (peek() - '0');
      ++at;
    }
    return refer(number, from);
  }

  constexpr int refer(int number, int from) noexcept {
    if (number == none || number > groups) {
      fail(no_such_group, at - from);
      return 0;
    }
    if (!closed[number]) {
      fail("this group has not ended yet", at - from);
    }
    asks = true;
    return b.add(pk::again, number);
  }

  // Sets

  constexpr int read_set() noexcept {
    const int from = at - 1;
    const int self = b.add(pk::set, 0, 0, take('^') ? negative : 0);
    int last = none;
    while (ok() && (last == none || !take(']'))) {
      if (ended()) {
        fail("this is never closed", at - from);
      }
      last = b.link(self, last, read_range());
    }
    return self;
  }

  /// Reads a character or a class in a set, or two characters with a hyphen
  /// between them.
  constexpr int read_range() noexcept {
    const int from = at;
    const int low = read_set_item();
    if (peek() != '-' || peek(1) == ']' ||
        at + 1 == static_cast<int>(text.size())) { // or a hyphen at the end
      return low;
    }
    ++at;
    const int high = read_set_item();
    if (!ok()) {
      return low;
    }
    cnode &all = b.nodes[low];
    if (all.kind != pk::chr || b.nodes[high].kind != pk::chr) {
      fail("a class can't be the end of a range", at - from);
    } else if (all.a > b.nodes[high].a) {
      fail("this range ends before it begins", at - from);
    }
    all.kind = pk::range;
    all.b = b.nodes[high].a;
    return low;
  }

  constexpr int read_set_item() noexcept {
    if (ended()) { // read_set() says so
      return 0;
    }
    const character c = read_character(text, at);
    at += c.size;
    if (c.code != '\\') {
      return b.add(pk::chr, c.code);
    }
    const int found = read_class();
    return found != none ? found
                         : b.add(pk::chr, take('b') ? '\b' : read_escaped());
  }

  // What begins with a parenthesis

  constexpr int read_group() noexcept {
    const int from = at - 1;
    if (!take('?')) {
      return read_capture(from, 0, 0);
    }
    if (take(':')) {
      return read_inside(from);
    }
    if (take('=')) {
      return wrap(pk::look, read_inside(from));
    }
    if (take('!')) {
      return wrap(pk::look, read_inside(from), 0, 0, negative);
    }
    if (take("<=")) {
      return wrap(pk::look, read_inside(from), 0, 0, behind);
    }
    if (take("<!")) {
      return wrap(pk::look, read_inside(from), 0, 0, behind | negative);
    }
    if (take('>')) {
      return wrap(pk::atomic, read_inside(from));
    }
    if (take('(')) {
      return read_test(from);
    }
    if (take("P=")) {
      const int name = at;
      return refer(read_name(')'), name);
    }
    if (take("P<")) {
      return read_named(from);
    }
    return read_flags(from);
  }

  /// Reads up to the end of a group.
  constexpr int read_inside(int from) noexcept {
    if (!enter()) {
      return 0;
    }
    const bool was_spaced = spaced;
    const int inside = read_alternatives();
    close(')', from);
    spaced = was_spaced;
    --depth;
    return inside;
  }

  constexpr int read_capture(int from, int at_name, int size) noexcept {
    if (groups == most_groups) {
      fail("this regex has too many groups");
      return 0;
    }
    const int number = ++groups;
    name_at[number] = at_name;
    name_size[number] = size;
    const int inside = read_inside(from);
    closed[number] = true;
    return wrap(pk::group, inside, number);
  }

  constexpr std::string_view name_of(int from, int size) const noexcept {
    return text.substr(static_cast<std::size_t>(from),
                       static_cast<std::size_t>(size));
  }

  /// Reads the name of a group. Gives its number, or none when there is no
  /// group with that name yet.
  constexpr int read_name(char last) noexcept {
    const int from = at;
    while (!ended() && (is_name(peek()) || byte_at(text, at) >= 0x80)) {
      ++at;
    }
    const std::string_view name = name_of(from, at - from);
    if (name.empty() || is_digit(name[0])) {
      fail("the name of a group is missing here", at - from);
    }
    need(last, "the name has to end here");
    int number = groups;
    while (number > 0 && name_of(name_at[number], name_size[number]) != name) {
      --number;
    }
    return number == 0 ? none : number;
  }

  constexpr int read_named(int from) noexcept {
    const int name = at;
    if (read_name('>') != none) {
      fail("another group has this name", at - name);
    }
    return ok() ? read_capture(from, name, at - name - 1) : 0;
  }

  /// Reads (?(1)yes|no), whose first parentheses have been read.
  constexpr int read_test(int from) noexcept {
    const int name = at;
    int number = read_number();
    if (number == none) {
      number = read_name(')');
    } else {
      need(')', "the number has to end here");
    }
    if (number == none || number == 0) {
      fail(no_such_group, at - name);
    }
    asks = true;
    if (number > most_tested) {
      most_tested = number;
      tested_at = name;
    }
    if (!enter()) {
      return 0;
    }
    const int self = b.add(pk::test, number);
    const int first = b.link(self, none, read_sequence());
    if (take('|')) {
      b.link(self, first, read_sequence());
    }
    if (peek() == '|') {
      fail("a condition has only two branches");
    }
    close(')', from);
    --depth;
    return self;
  }

  // Flags

  /// Reads (?i:...) or (?-i:...).
  constexpr int read_flags(int from) noexcept {
    const bool was_spaced = spaced;
    int on = 0;
    int off = 0;
    bool is_off = false;
    for (; ok() && peek() != ':' && peek() != ')'; ++at) {
      const int one = flag_of(peek());
      if (ended()) {
        fail("this is never closed", at - from);
      }
      if (peek() == '-' && !is_off) {
        is_off = true;
      } else if (one == none ||
                 (is_off && (one & (only_ascii | unicode)) != 0)) {
        fail("there is no such group or flag");
      } else {
        (is_off ? off : on) |= one;
      }
    }
    if (on == 0 && off == 0 && !is_off) {
      fail("there is no such group or flag");
    }
    if (is_off && off == 0) {
      fail("a flag is missing here");
    }
    if ((on & off) != 0 || ((on & only_ascii) != 0 && (on & unicode) != 0)) {
      fail("these flags contradict each other");
    }
    need(':', "the flags of a whole regex go behind its last /");
    spaced = (spaced || (on & verbose) != 0) && (off & verbose) == 0;
    const int inside = read_inside(from);
    spaced = was_spaced;
    return wrap(pk::mode, inside, on,
                (on & unicode) != 0 ? off | only_ascii : off);
  }
};

} // namespace ctlark::detail

#endif
