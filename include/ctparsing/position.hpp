#ifndef CTPARSING__POSITION__HPP
#define CTPARSING__POSITION__HPP

#include "../ctll/utilities.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

namespace ctparsing {

/// A place in a text: its bytes from 0, its lines and columns from 1. A column
/// is a character, which can have several bytes.
CTLL_EXPORT struct source_position {
  std::size_t offset = 0;
  std::size_t line = 1;
  std::size_t column = 1;
};

namespace detail {

/// Whether a byte of UTF-8 begins a character.
constexpr bool begins_character(char byte) noexcept {
  return (static_cast<unsigned char>(byte) & 0xC0) != 0x80;
}

} // namespace detail

/// The line and the column of a byte. It counts from the begin of the text, or
/// from a place before that byte.
CTLL_EXPORT constexpr source_position
locate(std::string_view text, std::size_t offset,
       source_position from = {}) noexcept {
  const std::size_t to = offset < text.size() ? offset : text.size();
  for (; from.offset < to; ++from.offset) {
    if (text[from.offset] == '\n') {
      ++from.line;
      from.column = 1;
    } else if (detail::begins_character(text[from.offset])) {
      ++from.column;
    }
  }
  return from;
}

} // namespace ctparsing

#endif
