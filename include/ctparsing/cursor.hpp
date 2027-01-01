#ifndef CTPARSING__CURSOR__HPP
#define CTPARSING__CURSOR__HPP

#include "characters.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <string_view>
#endif

// A place in the text of a grammar, and the small things that both readers
// find there.

namespace ctparsing::detail {

constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
constexpr bool is_lower(char c) noexcept { return c >= 'a' && c <= 'z'; }
constexpr bool is_upper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
constexpr bool is_name(char c) noexcept {
  return is_digit(c) || is_lower(c) || is_upper(c) || c == '_';
}

/// The value of a hexadecimal digit, or none.
constexpr int digit_value(char c) noexcept {
  return is_digit(c)              ? c - '0'
         : (c >= 'a' && c <= 'f') ? c - 'a' + 10
         : (c >= 'A' && c <= 'F') ? c - 'A' + 10
                                  : none;
}

struct cursor {
  static constexpr int max_depth = 64;
  static constexpr int max_number = 1000000;

  std::string_view text;
  int at = 0;
  int depth = 0;                 ///< how many groups are open
  const char *problem = nullptr; ///< what is wrong, once something is
  int problem_at = 0;            ///< the first character that fits nowhere

  constexpr bool ok() const noexcept { return problem == nullptr; }
  constexpr bool ended() const noexcept {
    return at >= static_cast<int>(text.size());
  }

  /// Notes what is wrong, which may be some bytes back. The first mistake
  /// counts.
  constexpr bool fail(const char *why, int back = 0) noexcept {
    if (ok()) {
      problem = why;
      problem_at = at - back;
    }
    return false;
  }

  constexpr char peek(int ahead = 0) const noexcept {
    const auto i = static_cast<std::size_t>(at + ahead);
    return i < text.size() ? text[i] : '\0';
  }
  constexpr bool take(char c) noexcept {
    if (ended() || peek() != c) {
      return false;
    }
    ++at;
    return true;
  }
  constexpr bool take(std::string_view word) noexcept {
    if (!is_at(text, at, word)) {
      return false;
    }
    at += static_cast<int>(word.size());
    return true;
  }
  constexpr bool need(char c, const char *otherwise) noexcept {
    return take(c) || fail(otherwise);
  }
  /// Goes behind the end of what has begun at a place.
  constexpr bool close(char c, int from) noexcept {
    return take(c) || fail("this is never closed", at - from);
  }

  constexpr bool enter() noexcept {
    return ++depth <= max_depth || fail("this is nested too deeply");
  }

  /// Reads a number, or gives none when there is no digit.
  constexpr int read_number() noexcept {
    if (!is_digit(peek())) {
      return none;
    }
    const int from = at;
    int value = 0;
    for (; is_digit(peek()); ++at) {
      value = value * 10 + (peek() - '0');
      if (value > max_number) {
        fail("this number is too large", at - from);
        return 0;
      }
    }
    return value;
  }

  /// The next character of a text or a regex in a grammar. lark evaluates \n,
  /// \x41 and their like before it does anything else. Gives none at the end.
  constexpr character next() noexcept {
    if (ended()) {
      return {none, 0};
    }
    if (peek() != '\\') {
      return read_character(text, at);
    }
    switch (peek(1)) {
    case 'n':
      return {'\n', 2};
    case 't':
      return {'\t', 2};
    case 'r':
      return {'\r', 2};
    case 'f':
      return {'\f', 2};
    case 'x':
      return next_code(2);
    case 'u':
      return next_code(4);
    case 'U':
      return next_code(8);
    default:
      return {'\\', 1};
    }
  }

private:
  constexpr character next_code(int digits) noexcept {
    int code = 0;
    for (int i = 2; i < digits + 2; ++i) {
      const int value = digit_value(peek(i));
      code = code * 16 + value;
      if (value == none || code > 0x10FFFF) {
        fail("this is not the number of a character");
        return {none, 0};
      }
    }
    return {code, digits + 2};
  }
};

} // namespace ctparsing::detail

#endif
