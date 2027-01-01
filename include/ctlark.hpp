#ifndef CTLARK__HPP
#define CTLARK__HPP

#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#endif

#include "ctlark/compile.hpp"
#include "ctlark/diag.hpp"
#include "ctlark/earley.hpp"
#include "ctlark/lift.hpp"
#include "ctlark/text.hpp"
#include "ctlark/tree.hpp"
#include "ctll/fixed_string.hpp"
#include "ctll/list.hpp"
#include "ctll/utilities.hpp"

// ctlark: compile-time Lark. Grammars are data, not code:
//
//   constexpr ctll::fixed_string grammar = R"(
//       start: WORD "," WORD "!"
//       WORD: /\w+/
//       %ignore " "
//   )";
//
//   constexpr auto t = ctlark::parse<grammar, "Hello, World!">();
//   static_assert(t.repr() ==
//       "Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])");
//
// The grammar TEXT is read while your code compiles, lowered to
// constexpr tables, and the input is
// parsed by a constexpr Earley parser - so the full class of
// context-free grammars works, left recursion and all. The resulting
// tree is a TYPE shaped exactly like lark's: Tree nodes with data and
// children, Token leaves, after ?/_ inlining, anonymous-token
// filtering and -> aliases.

namespace ctlark {

// the default start rule, like lark's
inline constexpr ctll::fixed_string default_start_rule = "start";

namespace detail {

// one instantiation per grammar text
template <CTLARK_STRING_INPUT grammar_text> struct grammar_def {
#if CTLL_CNTTP_COMPILER_CHECK
  static constexpr auto text = grammar_text;
#else
  static constexpr auto &text = grammar_text;
#endif

  static constexpr auto make() noexcept {
    char buf[text.size() + 1]{};
    for (std::size_t i = 0; i < text.size(); ++i) {
      buf[i] = static_cast<char>(text[i]);
    }
    return compile_tables<text.size()>(std::string_view{buf, text.size()});
  }
  static constexpr auto made = make();
  static constexpr bool ok = made.ok;
  static constexpr bool text_ok = made.text_ok;
  // where the text stops being a grammar (0 when it is one)
  static constexpr std::size_t text_error_pos = made.text_error_at;

  static constexpr auto tables = exact_tables<made>();
  static constexpr grammar_view view = tables.view();
};

/// One try to parse, with the usual sizes of memory or with the largest.
template <typename Grammar, const auto &In, int Start, bool IsUsual>
struct attempt {
  static constexpr parse_sizes sizes =
      sizes_for(Grammar::view, In.size(), IsUsual);
  static constexpr auto made = parse_within<Grammar, In, sizes>(Start);
};

/// The first try that had enough memory, or else the last one.
template <typename Grammar, const auto &In, int Start>
using best_attempt =
    attempt<Grammar, In, Start,
            attempt<Grammar, In, Start, true>::made.failure.kind !=
                perr::overflow>;

// one instantiation per (grammar, input, start): the flat parse
template <CTLARK_STRING_INPUT grammar_text, CTLARK_STRING_INPUT input,
          CTLARK_STRING_INPUT start>
struct parse_def {
  using def = grammar_def<grammar_text>;
#if CTLL_CNTTP_COMPILER_CHECK
  static constexpr auto in = input;
  static constexpr auto start_name = start;
#else
  static constexpr auto &in = input;
  static constexpr auto &start_name = start;
#endif

  static constexpr int find_start() noexcept {
    char buf[start_name.size() + 1]{};
    for (std::size_t i = 0; i < start_name.size(); ++i) {
      buf[i] = static_cast<char>(start_name[i]);
    }
    return def::view.find_rule(std::string_view{buf, start_name.size()});
  }
  static constexpr int start_sym = find_start();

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

// does the grammar text parse and lower to a usable grammar?
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar>
constexpr bool grammar_valid = detail::grammar_def<grammar>::ok;

/// What is wrong with a grammar and, when its text can't be read, where. Empty
/// when nothing is.
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar>
constexpr std::string_view grammar_error() noexcept {
  if constexpr (detail::grammar_def<grammar>::ok) {
    return std::string_view{};
  } else { // so nothing gets parsed here
    return detail::message_storage<detail::parse_def<
        grammar, default_start_rule, default_start_rule>>::view;
  }
}

// does the input parse? (false also when the grammar itself is bad -
// check grammar_valid to tell the two apart)
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT input,
                      CTLARK_STRING_INPUT start = default_start_rule>
constexpr bool is_valid = detail::parse_def<grammar, input, start>::result.ok;

// what went wrong, as a value: the error kind, byte offset, line,
// column and the expected terminals (kind == error_kind::none when the
// parse succeeded)
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT input,
                      CTLARK_STRING_INPUT start = default_start_rule>
constexpr error_info_t error_info() noexcept {
  return detail::error_info_of<detail::parse_def<grammar, input, start>>();
}

// the rendered diagnostic - location, source snippet with a caret, and
// the expected terminals - as a static string ("" when the parse
// succeeded):
//
//   ctlark: lexical error at line 1, column 7: no expected terminal matches
//     [1, 2,]
//           ^
//   expected: SIGNED_NUMBER, ']', ESCAPED_STRING
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT input,
                      CTLARK_STRING_INPUT start = default_start_rule>
constexpr std::string_view error_message() noexcept {
  using pd = detail::parse_def<grammar, input, start>;
  if constexpr (detail::classify<pd>() == error_kind::none) {
    return std::string_view{};
  } else {
    return detail::message_storage<pd>::view;
  }
}

// like error_info, for the grammar alone: bad_grammar_text failures
// carry the line and column IN THE GRAMMAR TEXT where its parse stopped
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar>
constexpr error_info_t grammar_error_info() noexcept {
  using gd = detail::grammar_def<grammar>;
  error_info_t e{};
  if constexpr (!gd::text_ok) {
    e.kind = error_kind::bad_grammar_text;
    e.position = gd::text_error_pos;
    const source_position at =
        locate(detail::grammar_text<gd>::view, e.position);
    e.line = at.line;
    e.column = at.column;
  } else if constexpr (!gd::ok) {
    e.kind = error_kind::bad_grammar;
  }
  return e;
}

#ifdef CTLARK_VERBOSE_ERRORS
namespace detail {

// instantiated on a failed parse<>() so the compiler's backtrace shows
// the error kind, line and column as template arguments
template <error_kind Kind, std::size_t Line, std::size_t Column>
struct parse_failed_at {
  static_assert(
      Kind == error_kind::none,
      "ctlark: the parse failed - the error kind, line and column are the "
      "template arguments of parse_failed_at<...> in this diagnostic");
  static constexpr bool instantiated = true;
};

#if CTLL_CNTTP_COMPILER_CHECK
inline constexpr std::size_t verbose_headline_len = 72;

// a char-array NTTP prints as a readable string literal in compiler
// backtraces (a fixed_string would print as char32_t code points)
struct diag_text {
  char data[verbose_headline_len + 1]{};
};

// the first line of the rendered error
template <typename PD> constexpr diag_text verbose_headline() noexcept {
  diag_text t{};
  const std::string_view m = message_storage<PD>::view;
  for (std::size_t i = 0;
       i < m.size() && i < verbose_headline_len && m[i] != '\n'; ++i) {
    t.data[i] = m[i];
  }
  return t;
}

// the C++20 spelling also carries the headline text itself
template <diag_text Msg, error_kind Kind, std::size_t Line, std::size_t Column>
struct parse_failed {
  static_assert(
      Kind == error_kind::none,
      "ctlark: the parse failed - the message, error kind, line and column are "
      "the template arguments of parse_failed<...> in this diagnostic");
  static constexpr bool instantiated = true;
};
#endif

} // namespace detail

// instantiate the failure marker for a (grammar, input, start) so the
// kind, line, column (and in C++20 the headline) appear in the
// compiler's backtrace; a no-op when the parse succeeded. Format
// layers built on ctlark call this from their own parse() gates.
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT input,
                      CTLARK_STRING_INPUT start = default_start_rule>
constexpr bool verbose_report() noexcept {
  using pd = detail::parse_def<grammar, input, start>;
  if constexpr (detail::classify<pd>() != error_kind::none) {
    constexpr error_info_t vei = error_info<grammar, input, start>();
#if CTLL_CNTTP_COMPILER_CHECK
    static_assert(detail::parse_failed<detail::verbose_headline<pd>(), vei.kind,
                                       vei.line, vei.column>::instantiated);
#else
    static_assert(
        detail::parse_failed_at<vei.kind, vei.line, vei.column>::instantiated);
#endif
  }
  return true;
}
#endif

// parse the input into a Tree/Token type; any failure is a compile
// error with a static_assert naming the stage that failed and the
// query to run for the details (define CTLARK_VERBOSE_ERRORS to also
// get the kind, line and column embedded in the compiler's backtrace)
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT input,
                      CTLARK_STRING_INPUT start = default_start_rule>
constexpr auto parse() noexcept {
  using pd = detail::parse_def<grammar, input, start>;
  static_assert(pd::def::text_ok,
                "ctlark: the grammar text is not valid Lark - print "
                "ctlark::grammar_error_info<grammar>() for the line and column "
                "(see the README for the supported subset)");
  static_assert(!pd::def::text_ok || pd::def::ok,
                "ctlark: the grammar is not usable - print "
                "ctlark::grammar_error<grammar>() for the reason");
  static_assert(!pd::def::ok || pd::start_sym >= 0,
                "ctlark: the start rule is not defined in the grammar");
  static_assert(
      pd::start_sym < 0 || pd::result.failure.kind != detail::perr::lex,
      "ctlark: lexical error - no expected terminal matches the input; print "
      "ctlark::error_message<grammar, input>() for the location and the "
      "expected terminals");
  static_assert(
      pd::start_sym < 0 || pd::result.failure.kind != detail::perr::parse,
      "ctlark: syntax error - the input does not match the grammar; print "
      "ctlark::error_message<grammar, input>() for the location and the "
      "expected terminals");
  static_assert(pd::start_sym < 0 ||
                    pd::result.failure.kind != detail::perr::overflow,
                "ctlark: an internal pool overflowed - the input is too large "
                "for the compiled "
                "limits (see the README section on constexpr budgets)");
#ifdef CTLARK_VERBOSE_ERRORS
  (void)verbose_report<grammar, input, start>();
#endif
  if constexpr (pd::result.ok) {
    return typename detail::lift_node<pd::def::tables, pd::in, pd::result,
                                      pd::result.root()>::type{};
  } else {
    return tree<text<>>{}; // unreachable: the static_asserts fired
  }
}

// the Python-flavoured spelling: ctlark::lark<grammar>::parse<input>()
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar_text> struct lark {
  static constexpr bool valid = grammar_valid<grammar_text>;

  static constexpr std::string_view error() noexcept {
    return grammar_error<grammar_text>();
  }

  template <CTLARK_STRING_INPUT input,
            CTLARK_STRING_INPUT start = default_start_rule>
  static constexpr auto parse() noexcept {
    return ctlark::parse<grammar_text, input, start>();
  }

  template <CTLARK_STRING_INPUT input,
            CTLARK_STRING_INPUT start = default_start_rule>
  static constexpr bool matches = ctlark::is_valid<grammar_text, input, start>;
};

} // namespace ctlark

// the debugging toolbox builds on grammar_def/parse_def above
#include "ctlark/debug.hpp"

#endif
