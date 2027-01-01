#ifndef CTPARSING__UNEXPECTED__HPP
#define CTPARSING__UNEXPECTED__HPP

#include "../ctll/utilities.hpp"
#include "diag.hpp"
#include "error.hpp"
#include "node.hpp"
#include "parse_memory.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#include <vector>
#endif

// What becomes of a text that doesn't match its grammar. A program that runs
// gets one of the exceptions that Python's lark has for this:
//
//   try {
//     const auto tree = parser.parse(line);
//   } catch (const ctparsing::unexpected_input &error) {
//     std::cerr << error.what() << '\n';
//   }
//
// or asks with try_parse(), which gives a `parsed`.

namespace ctparsing {

/// Names that lie side by side.
CTLL_EXPORT struct name_list {
  using value_type = std::string_view;
  using const_iterator = const std::string_view *;

  const std::string_view *first;
  std::size_t count;

  constexpr const std::string_view *begin() const noexcept { return first; }
  constexpr const std::string_view *end() const noexcept {
    return first + count;
  }
  constexpr std::size_t size() const noexcept { return count; }
  constexpr std::string_view operator[](std::size_t i) const noexcept {
    return first[i];
  }
};

/// A text doesn't match its grammar. what() says where, shows the line, and
/// lists what could have come there.
CTLL_EXPORT class unexpected_input : public lark_error {
public:
  unexpected_input(std::string_view message, std::string_view context,
                   const error_info_t &info)
      : lark_error(message), context_(context.begin(), context.end()),
        info_(info) {}

  /// Both count from 1, and a column is a character.
  std::size_t line() const noexcept { return info_.line; }
  std::size_t column() const noexcept { return info_.column; }
  /// The place in the text, in bytes from 0.
  std::size_t pos_in_stream() const noexcept { return info_.position; }
  /// The terminals that could have come there, but no more than twelve: their
  /// names, or their texts if they have no name.
  name_list expected() const noexcept {
    return {info_.expected, static_cast<std::size_t>(info_.expected_count)};
  }
  /// The line, and another one with a mark below the place.
  std::string_view get_context() const noexcept {
    return std::string_view{context_.data(), context_.size()};
  }

private:
  std::vector<char> context_;
  error_info_t info_;
};

/// There is something that no terminal matches.
CTLL_EXPORT class unexpected_characters : public unexpected_input {
public:
  using unexpected_input::unexpected_input;
};

/// The text ends too early.
CTLL_EXPORT class unexpected_eof : public unexpected_input {
public:
  using unexpected_input::unexpected_input;
};

namespace detail {

/// Writes what is wrong with a text, as error_message() does.
struct failure_format {
  parse_failure failure;
  std::size_t length; ///< of the text
  std::string_view start;

  template <typename Sink>
  constexpr void operator()(Sink &out, const place &root) const {
    render_error(out, *root.grammar, kind_of(failure.kind),
                 std::string_view{root.text, length},
                 static_cast<std::size_t>(failure.at), failure, start, {});
  }
};

/// A template only so that nobody pays for it who doesn't use it.
template <typename Format>
[[noreturn]] void throw_unexpected(const place &root, const Format &format) {
  const std::string_view text{root.text, format.length};
  const error_info_t info = info_of(*root.grammar, format.failure, text);
  keep_sink message{};
  format(message, root);
  keep_sink context{};
  put_context(context, text, info.position, "");
  context.put("\n");
  if (info.kind == error_kind::lex) {
    fail(unexpected_characters{message.view(), context.view(), info});
  }
  if (info.kind == error_kind::parse) {
    fail(unexpected_eof{message.view(), context.view(), info});
  }
  fail(lark_error{message.view()});
}

// A constant can't throw. So a compiler that makes one stops at one of these
// functions, which are not constexpr, and says its name.
inline void no_expected_terminal_matches_here() {}
inline void the_text_ends_too_early() {}
inline void the_text_needs_too_much_memory() {}
inline void the_start_rule_is_not_defined() {}

/// Compilers show the line and the column as arguments of this function. GCC
/// wants one way through it that is a constant, which is that of no failure.
template <typename Size>
constexpr void stop_at_line_and_column(Size, Size, perr kind) {
  if (kind == perr::lex) {
    no_expected_terminal_matches_here();
  } else if (kind == perr::parse) {
    the_text_ends_too_early();
  } else if (kind == perr::no_start) {
    the_start_rule_is_not_defined();
  } else if (kind == perr::overflow) {
    the_text_needs_too_much_memory();
  }
}

/// Says that a text could not be parsed.
constexpr void report(const place &root, const failure_format &format) {
  if (is_constant_evaluated()) {
    const auto at = static_cast<std::size_t>(format.failure.at);
    const source_position here =
        ctparsing::locate(std::string_view{root.text, format.length}, at);
    stop_at_line_and_column(here.line, here.column, format.failure.kind);
  } else {
    throw_unexpected(root, format);
  }
}

} // namespace detail

} // namespace ctparsing

#endif
