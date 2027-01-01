#ifndef CTPARSING__ERROR__HPP
#define CTPARSING__ERROR__HPP

#include "../ctll/utilities.hpp"
#include "output.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string_view>
#include <vector>
#endif

namespace ctparsing {

/// What ctparsing throws when something goes wrong while a program runs.
CTLL_EXPORT class lark_error : public std::exception {
public:
  explicit lark_error(std::string_view message) : message_(message.size() + 1) {
    message.copy(message_.data(), message.size());
  }
  const char *what() const noexcept override { return message_.data(); }

private:
  std::vector<char> message_;
};

namespace detail {

/// Keeps what is written. Needs no <string>, which is slow to compile.
struct keep_sink {
  std::vector<char> text;

  void put(std::string_view more) {
    const std::size_t size = text.size();
    text.resize(size + more.size());
    more.copy(text.data() + size, more.size());
  }
  std::string_view view() const noexcept {
    return std::string_view{text.data(), text.size()};
  }
};

template <typename Error> [[noreturn]] void fail([[maybe_unused]] Error error) {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
  throw error;
#else
  std::abort();
#endif
}

// No constant can come out of these functions. So a compiler that meets one of
// them in a constant stops there, and says its name and its arguments.

[[noreturn]] inline void a_tree_has_no_value() {
  fail(lark_error{"ctparsing: a tree has no value, only a token has one"});
}

[[noreturn]] inline void an_optional_part_that_is_not_there_has_no_value() {
  fail(lark_error{"ctparsing: an optional part [...] that isn't there has no "
                  "value. Ask `if (child)` first, or write (...)? in the "
                  "grammar, which leaves nothing in the tree"});
}

[[noreturn]] inline void a_tree_has_no_child(std::ptrdiff_t number,
                                             std::size_t count) {
  keep_sink out{};
  out.put("ctparsing: there is no child ");
  put_number(out, number);
  out.put(" among ");
  put_number(out, static_cast<std::int64_t>(count));
  fail(lark_error{out.view()});
}

[[noreturn]] inline void a_tree_has_other_children(std::size_t wanted,
                                                   std::size_t count) {
  keep_sink out{};
  out.put("ctparsing: a tree was expected to have ");
  put_number(out, static_cast<std::int64_t>(wanted));
  out.put(" children, and has ");
  put_number(out, static_cast<std::int64_t>(count));
  fail(lark_error{out.view()});
}

[[noreturn]] inline void nothing_was_found() {
  fail(lark_error{"ctparsing: nothing was found, so there is no first one"});
}

} // namespace detail

} // namespace ctparsing

#endif
