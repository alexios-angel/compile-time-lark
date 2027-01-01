#ifndef CTLARK__POSITION__HPP
#define CTLARK__POSITION__HPP

#include "../ctll/utilities.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

namespace ctlark {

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

CTLL_EXPORT constexpr source_position locate(std::string_view text,
                                             std::size_t offset) noexcept {
  source_position p{};
  p.offset = offset < text.size() ? offset : text.size();
  for (std::size_t i = 0; i < p.offset; ++i) {
    if (text[i] == '\n') {
      ++p.line;
      p.column = 1;
    } else if (detail::begins_character(text[i])) {
      ++p.column;
    }
  }
  return p;
}

} // namespace ctlark

#endif
