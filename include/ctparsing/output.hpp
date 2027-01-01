#ifndef CTPARSING__OUTPUT__HPP
#define CTPARSING__OUTPUT__HPP

#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#endif

#include "text.hpp"

// Code that writes text hands it to a sink, which is anything with a function
// put(). So the same code can count characters, fill an array with them, or
// compare them with what they should be.

namespace ctparsing::detail {

struct count_sink {
  std::size_t size = 0;

  constexpr void put(std::string_view text) noexcept { size += text.size(); }
};

struct copy_sink {
  char *to;

  constexpr void put(std::string_view text) noexcept {
    for (const char c : text) {
      *to++ = c;
    }
  }
};

/// Compares what is written with a text.
struct compare_sink {
  std::string_view rest;
  bool is_same = true;

  constexpr void put(std::string_view text) noexcept {
    is_same = is_same && rest.substr(0, text.size()) == text;
    rest.remove_prefix(text.size() < rest.size() ? text.size() : rest.size());
  }
};

/// Hands text on to a stream, such as std::cout.
template <typename Stream> struct stream_sink {
  Stream &out;

  void put(std::string_view text) {
    out.write(text.data(), static_cast<std::ptrdiff_t>(text.size()));
  }
};

template <typename Sink>
constexpr void put_number(Sink &out, std::int64_t number) {
  char digits[20]{};
  std::size_t at = 20;
  const bool is_negative = number < 0;
  do {
    const auto digit = static_cast<int>(number % 10);
    digits[--at] = static_cast<char>('0' + (is_negative ? -digit : digit));
    number /= 10;
  } while (number != 0);
  out.put(is_negative ? "-" : "");
  out.put(std::string_view{digits + at, 20 - at});
}

template <typename Sink>
constexpr void put_times(Sink &out, std::string_view text, std::size_t times) {
  for (std::size_t i = 0; i < times; ++i) {
    out.put(text);
  }
}

template <typename Sink>
constexpr void put_escaped(Sink &out, char c, char quote) {
  const auto code = static_cast<unsigned char>(c);
  const std::string_view hex = "0123456789abcdef";
  if (c == '\n') {
    out.put("\\n");
  } else if (c == '\r') {
    out.put("\\r");
  } else if (c == '\t') {
    out.put("\\t");
  } else if (code < 0x20 || code == 0x7F) {
    out.put("\\x");
    out.put(hex.substr(code / 16, 1));
    out.put(hex.substr(code % 16, 1));
  } else {
    out.put(c == quote || c == '\\' ? "\\" : "");
    out.put(std::string_view{&c, 1});
  }
}

/// Writes a text as Python's repr() does, but leaves all characters beyond
/// ASCII as they are.
template <typename Sink>
constexpr void put_quoted(Sink &out, std::string_view text) {
  const bool is_double = text.find('\'') != std::string_view::npos &&
                         text.find('"') == std::string_view::npos;
  const char quote = is_double ? '"' : '\'';
  out.put(std::string_view{&quote, 1});
  for (const char c : text) {
    put_escaped(out, c, quote);
  }
  out.put(std::string_view{&quote, 1});
}

/// The text that Writer::write(sink) writes, as a constant.
template <typename Writer> struct written {
  static constexpr std::size_t measure() noexcept {
    count_sink out{};
    Writer::write(out);
    return out.size;
  }
  static constexpr std::size_t size = measure();

  struct array {
    char content[size + 1]{};
  };
  static constexpr array make() noexcept {
    array filled{};
    copy_sink out{filled.content};
    Writer::write(out);
    return filled;
  }
  static constexpr array made = make();
  static constexpr std::string_view view{made.content, size};
};

/// The bytes of a ctll::fixed_string, which has each of them in a char32_t.
template <const auto &Text> struct bytes_of {
  static constexpr std::size_t size = Text.size();

  struct array {
    char content[size + 1]{};

    constexpr std::string_view view() const noexcept {
      return std::string_view{content, size};
    }
  };
  static constexpr array make() noexcept {
    const auto from = Text; // GCC 9 would copy it for each element
    array filled{};
    for (std::size_t i = 0; i < size; ++i) {
      filled.content[i] = char_of(static_cast<int>(from[i]));
    }
    return filled;
  }
  static constexpr array made = make();
  static constexpr std::string_view view = made.view();
};

} // namespace ctparsing::detail

#endif
