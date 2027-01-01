#ifndef CTPARSING__NAMES__HPP
#define CTPARSING__NAMES__HPP

#include "cursor.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// lark names the terminals that have no name in the grammar: a comma is COMMA,
// "if" is IF, and whatever isn't that simple gets a number.

namespace ctparsing::detail {

inline constexpr std::string_view signs =
    ".,:;+-*/\\|?!@#$%^&_<>=\"'`~(){}[]\n\t ";
inline constexpr std::string_view names_of_signs[]{
    "DOT",      "COMMA",      "COLON",     "SEMICOLON",  "PLUS",
    "MINUS",    "STAR",       "SLASH",     "BACKSLASH",  "VBAR",
    "QMARK",    "BANG",       "AT",        "HASH",       "DOLLAR",
    "PERCENT",  "CIRCUMFLEX", "AMPERSAND", "UNDERSCORE", "LESSTHAN",
    "MORETHAN", "EQUAL",      "DBLQUOTE",  "QUOTE",      "BACKQUOTE",
    "TILDE",    "LPAR",       "RPAR",      "LBRACE",     "RBRACE",
    "LSQB",     "RSQB",       "NEWLINE",   "TAB",        "SPACE"};

/// The name of a text that is a sign or blank. Others have none.
constexpr std::string_view name_of_sign(std::string_view text) noexcept {
  if (text == "\r\n") {
    return "CRLF";
  }
  const std::size_t at = text.size() == 1 ? signs.find(text[0]) : signs.size();
  return at < signs.size() ? names_of_signs[at] : std::string_view{};
}

/// Whether a text can be a name, once its letters are upper case.
constexpr bool is_word(std::string_view text) noexcept {
  for (const char c : text) {
    if (!is_name(c)) {
      return false;
    }
  }
  return !text.empty() && !is_digit(text[0]);
}

/// A name that ends with a number, such as __ANON_12.
struct numbered_name {
  char text[24]{};
  std::size_t size = 0;

  constexpr numbered_name(std::string_view begin, int number) noexcept {
    for (const char c : begin) {
      text[size++] = c;
    }
    int unit = 1;
    while (number / unit >= 10) {
      unit *= 10;
    }
    for (; unit > 0; unit /= 10) {
      text[size++] = static_cast<char>('0' + number / unit % 10);
    }
  }

  constexpr std::string_view view() const noexcept { return {text, size}; }
};

} // namespace ctparsing::detail

#endif
