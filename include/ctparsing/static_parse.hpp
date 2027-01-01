#ifndef CTPARSING__STATIC_PARSE__HPP
#define CTPARSING__STATIC_PARSE__HPP

#include "../ctll/fixed_string.hpp"
#include "../ctll/utilities.hpp"
#include "compile.hpp"
#include "earley.hpp"
#include "output.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#endif

// What becomes of a grammar and of a text that are template arguments. Each is
// a constant, which the compiler makes once.

namespace ctparsing {

/// The rule that a text has to match, as in lark.
inline constexpr ctll::fixed_string default_start_rule = "start";

namespace detail {

/// The tables of a grammar.
template <CTPARSING_STRING_INPUT grammar_text> struct grammar_def {
#if CTLL_CNTTP_COMPILER_CHECK
  static constexpr auto text = grammar_text;
#else
  static constexpr auto &text = grammar_text;
#endif

  static constexpr auto make() noexcept {
    const auto bytes = bytes_of<text>::made; // GCC 9 would copy it for each
    return compile_tables<text.size()>(bytes.view());
  }
  static constexpr auto made = make();
  static constexpr bool ok = made.ok;
  static constexpr bool text_ok = made.text_ok;
  /// Where the text stops being a grammar. 0 when it is one.
  static constexpr std::size_t text_error_pos = made.text_error_at;

  static constexpr auto tables = exact_tables<made>();
  static constexpr grammar_view view = tables.view();
};

/// One try to parse, with the memory of some level.
template <typename Grammar, const auto &In, int Start, int Level>
struct attempt {
  static constexpr parse_sizes sizes =
      sizes_for(Grammar::view, In.size(), Level);
  static constexpr auto made = parse_within<Grammar, In, sizes>(Start);
};

/// The first try that had enough memory, or else the last one.
template <typename Grammar, const auto &In, int Start, int Level = 0>
constexpr auto find_attempt() noexcept {
  using here = attempt<Grammar, In, Start, Level>;
  if constexpr (here::made.failure.kind == perr::overflow &&
                Level < last_level) {
    return find_attempt<Grammar, In, Start, Level + 1>();
  } else {
    return here{};
  }
}
template <typename Grammar, const auto &In, int Start>
using best_attempt = decltype(find_attempt<Grammar, In, Start>());

/// The tree of a text, or the reason why it has none.
template <CTPARSING_STRING_INPUT grammar_text, CTPARSING_STRING_INPUT input,
          CTPARSING_STRING_INPUT start>
struct parse_def {
  using def = grammar_def<grammar_text>;
#if CTLL_CNTTP_COMPILER_CHECK
  static constexpr auto in = input;
  static constexpr auto start_name = start;
#else
  static constexpr auto &in = input;
  static constexpr auto &start_name = start;
#endif

  static constexpr int start_sym =
      def::view.find_rule(bytes_of<start_name>::view);

  static constexpr auto make() noexcept {
    if constexpr (!def::ok || start_sym < 0) {
      return parse_result<1>{}; // ok = false
    } else {
      return exact_result<best_attempt<def, in, start_sym>::made>();
    }
  }
  static constexpr auto result = make();
};

} // namespace detail

} // namespace ctparsing

#endif
