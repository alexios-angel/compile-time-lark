#ifndef CTLARK__DIAG__HPP
#define CTLARK__DIAG__HPP

#include "../ctll/utilities.hpp"
#include "earley.hpp"
#include "tree.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#endif

// Queryable diagnostics for failed constexpr parses. is_valid<> stays
// a plain bool; when it is false, error_info() says WHAT failed and
// WHERE (kind, byte offset, line, column, the expected terminals) and
// error_message() renders the whole story as one static string:
//
//   ctlark: lexical error at line 1, column 7: no expected terminal matches
//     [1, 2,]
//           ^
//   expected: SIGNED_NUMBER, ']', ESCAPED_STRING
//
// Everything is computed at compile time; the message lives in static
// storage via the same size-pass/fill-pass idiom as tree repr().

namespace ctlark {

// what stage of a parse failed
CTLL_EXPORT enum class error_kind : std::uint8_t {
  none,             // the parse succeeded
  bad_grammar_text, // the grammar text is not valid Lark
  bad_grammar,   // the grammar text parsed but does not lower to usable tables
  no_start_rule, // the requested start rule is not defined in the grammar
  lex,           // no expected terminal matches the input at the position
  parse,         // the token stream does not derive from the start rule
  overflow       // an internal pool was exhausted (input too large)
};

CTLL_EXPORT constexpr std::string_view to_string(error_kind k) noexcept {
  switch (k) {
  case error_kind::none:
    return "none";
  case error_kind::bad_grammar_text:
    return "bad grammar text";
  case error_kind::bad_grammar:
    return "bad grammar";
  case error_kind::no_start_rule:
    return "no start rule";
  case error_kind::lex:
    return "lexical error";
  case error_kind::parse:
    return "syntax error";
  case error_kind::overflow:
    return "capacity overflow";
  }
  return "unknown";
}

// a byte offset resolved to 1-based line and column
CTLL_EXPORT struct source_position {
  std::size_t offset = 0;
  std::size_t line = 1;
  std::size_t column = 1;
};

CTLL_EXPORT constexpr source_position locate(std::string_view text,
                                             std::size_t offset) noexcept {
  source_position p{};
  if (offset > text.size()) {
    offset = text.size();
  }
  p.offset = offset;
  for (std::size_t i = 0; i < offset; ++i) {
    if (text[i] == '\n') {
      ++p.line;
      p.column = 1;
    } else {
      ++p.column;
    }
  }
  return p;
}

// everything a failed parse knows, as one value. For bad_grammar_text
// the position refers to the GRAMMAR text; for input failures (lex,
// parse, overflow) it refers to the input. expected[] holds the
// terminals some Earley item was waiting for at the failure point -
// named terminals by name, anonymous literals by their spelling.
CTLL_EXPORT struct error_info_t {
  error_kind kind = error_kind::none;
  std::size_t position = 0;
  std::size_t line = 1;
  std::size_t column = 1;
  std::string_view expected[static_cast<std::size_t>(detail::expected_cap)]{};
  int expected_count = 0;
  int expected_total = 0; // > expected_count when the list was capped

  constexpr bool ok() const noexcept { return kind == error_kind::none; }
};

namespace detail {

// display spelling of a terminal: named terminals by name, anonymous
// keyword literals by their content
constexpr bool term_is_literal(const grammar_view &g, int sym) noexcept {
  return g.syms[sym].keyword;
}
constexpr std::string_view term_display(const grammar_view &g,
                                        int sym) noexcept {
  if (term_is_literal(g, sym)) {
    return g.pool_view(g.syms[sym].lit_off, g.syms[sym].lit_len);
  }
  return g.name_of(sym);
}

// a sink that only measures (the size pass of the render)
struct count_sink {
  std::size_t at = 0;
  constexpr void put(std::string_view s) noexcept { at += s.size(); }
  constexpr void put_escaped(std::string_view s) noexcept {
    at += repr_escaped_size(s);
  }
};

template <typename Sink>
constexpr void put_uint(Sink &s, std::size_t v) noexcept {
  char buf[20]{};
  std::size_t n = 0;
  do {
    buf[n++] = static_cast<char>('0' + v % 10);
    v /= 10;
  } while (v > 0);
  for (std::size_t i = 0; i < n / 2; ++i) {
    const char t = buf[i];
    buf[i] = buf[n - 1 - i];
    buf[n - 1 - i] = t;
  }
  s.put(std::string_view{buf, n});
}

// the line around pos, windowed so the caret is always visible
inline constexpr std::size_t snippet_width = 72;
inline constexpr std::size_t snippet_caret_max = 60;

template <typename Sink>
constexpr void render_snippet(Sink &s, std::string_view text,
                              std::size_t pos) noexcept {
  if (pos > text.size()) {
    pos = text.size();
  }
  std::size_t ls = pos;
  while (ls > 0 && text[ls - 1] != '\n') {
    --ls;
  }
  std::size_t le = pos;
  while (le < text.size() && text[le] != '\n') {
    ++le;
  }
  std::size_t ws = ls;
  if (pos - ws > snippet_caret_max) {
    ws = pos - snippet_caret_max;
  }
  std::size_t we = le;
  if (we - ws > snippet_width) {
    we = ws + snippet_width;
  }
  s.put("\n  ");
  for (std::size_t i = ws; i < we; ++i) {
    const char c = text[i];
    s.put((c == '\t' || c == '\r') ? std::string_view{" "} : text.substr(i, 1));
  }
  s.put("\n  ");
  for (std::size_t i = ws; i < pos; ++i) {
    s.put(" ");
  }
  s.put("^");
}

template <typename Sink>
constexpr void render_expected(Sink &s, const grammar_view &g,
                               const parse_failure &failure) noexcept {
  for (int i = 0; i < failure.expected_count; ++i) {
    s.put(i == 0 ? "\nexpected: " : ", ");
    const int symbol = failure.expected[i];
    if (term_is_literal(g, symbol)) {
      s.put("'");
      s.put_escaped(term_display(g, symbol));
      s.put("'");
    } else {
      s.put(term_display(g, symbol));
    }
  }
  if (failure.expected_total > failure.expected_count) {
    s.put(", and ");
    put_uint(s, static_cast<std::size_t>(failure.expected_total -
                                         failure.expected_count));
    s.put(" more");
  }
}

/// What has gone wrong with a text that could not be read.
constexpr std::string_view name_of_error(error_kind kind) noexcept {
  switch (kind) {
  case error_kind::bad_grammar_text:
    return "the grammar text is not valid Lark";
  case error_kind::lex:
    return "lexical error";
  case error_kind::parse:
    return "syntax error";
  default:
    return "capacity overflow";
  }
}

constexpr std::string_view reason_of_error(error_kind kind,
                                           bool is_at_end) noexcept {
  switch (kind) {
  case error_kind::lex:
    return "no expected terminal matches";
  case error_kind::parse:
    return is_at_end ? "unexpected end of input"
                     : "the input does not match the grammar here";
  default:
    return "an internal pool was exhausted (the input is too large for the "
           "compiled limits)";
  }
}

// render the whole diagnostic; runs twice (a size pass with
// count_sink, then a fill pass with repr_sink into static storage)
template <typename Sink>
constexpr void render_error(Sink &s, const grammar_view &g, error_kind kind,
                            std::string_view text, std::size_t pos,
                            const parse_failure &failure,
                            std::string_view start_rule,
                            std::string_view grammar_problem) noexcept {
  if (kind == error_kind::none) {
    return;
  }
  if (kind == error_kind::bad_grammar) {
    s.put(grammar_problem);
    return;
  }
  if (kind == error_kind::no_start_rule) {
    s.put("ctlark: the start rule '");
    s.put(start_rule);
    s.put("' is not defined in the grammar");
    return;
  }

  const source_position at = locate(text, pos);
  s.put("ctlark: ");
  s.put(name_of_error(kind));
  s.put(" at line ");
  put_uint(s, at.line);
  s.put(", column ");
  put_uint(s, at.column);
  s.put(": ");
  s.put(kind == error_kind::bad_grammar_text
            ? grammar_problem
            : reason_of_error(kind, pos >= text.size()));
  render_snippet(s, text, pos);
  render_expected(s, g, failure);
}

// the characters of a def's fixed_string members, as string_views in
// static storage (fixed_strings hold char32_t units carrying bytes)
template <typename PD> struct input_text {
  static constexpr std::size_t length = PD::in.size();
  struct out_t {
    char content[length + 1]{};
  };
  static constexpr out_t make() noexcept {
    out_t o{};
    for (std::size_t i = 0; i < length; ++i) {
      o.content[i] = static_cast<char>(PD::in[i]);
    }
    return o;
  }
  static constexpr out_t content = make();
  static constexpr std::string_view view{content.content, length};
};

template <typename GD> struct grammar_text {
  static constexpr std::size_t length = GD::text.size();
  struct out_t {
    char content[length + 1]{};
  };
  static constexpr out_t make() noexcept {
    out_t o{};
    for (std::size_t i = 0; i < length; ++i) {
      o.content[i] = static_cast<char>(GD::text[i]);
    }
    return o;
  }
  static constexpr out_t content = make();
  static constexpr std::string_view view{content.content, length};
};

template <typename PD> struct start_text {
  static constexpr std::size_t length = PD::start_name.size();
  struct out_t {
    char content[length + 1]{};
  };
  static constexpr out_t make() noexcept {
    out_t o{};
    for (std::size_t i = 0; i < length; ++i) {
      o.content[i] = static_cast<char>(PD::start_name[i]);
    }
    return o;
  }
  static constexpr out_t content = make();
  static constexpr std::string_view view{content.content, length};
};

constexpr error_kind kind_of(perr failure) noexcept {
  switch (failure) {
  case perr::nothing:
    return error_kind::none;
  case perr::lex:
    return error_kind::lex;
  case perr::parse:
    return error_kind::parse;
  case perr::overflow:
    return error_kind::overflow;
  }
  return error_kind::parse;
}

// which error_kind a parse_def failed with (none when it succeeded)
template <typename PD> constexpr error_kind classify() noexcept {
  if constexpr (!PD::def::text_ok) {
    return error_kind::bad_grammar_text;
  } else if constexpr (!PD::def::ok) {
    return error_kind::bad_grammar;
  } else if constexpr (PD::start_sym < 0) {
    return error_kind::no_start_rule;
  } else {
    return kind_of(PD::result.failure.kind);
  }
}

/// What a parse of `text` failed at.
constexpr error_info_t info_of(const grammar_view &g,
                               const parse_failure &failure,
                               std::string_view text) noexcept {
  error_info_t e{};
  e.kind = kind_of(failure.kind);
  if (e.ok()) {
    return e;
  }
  const source_position place =
      locate(text, static_cast<std::size_t>(failure.at));
  e.position = place.offset;
  e.line = place.line;
  e.column = place.column;
  e.expected_count = failure.expected_count;
  e.expected_total = failure.expected_total;
  for (int i = 0; i < failure.expected_count; ++i) {
    e.expected[i] = term_display(g, failure.expected[i]);
  }
  return e;
}

template <typename PD> constexpr error_info_t error_info_of() noexcept {
  if constexpr (classify<PD>() == error_kind::bad_grammar_text) {
    error_info_t e{};
    e.kind = error_kind::bad_grammar_text;
    const source_position place =
        locate(grammar_text<typename PD::def>::view, PD::def::text_error_pos);
    e.position = place.offset;
    e.line = place.line;
    e.column = place.column;
    return e;
  } else if constexpr (!PD::def::ok || PD::start_sym < 0) {
    error_info_t e{};
    e.kind = classify<PD>();
    return e;
  } else {
    return info_of(PD::def::view, PD::result.failure, input_text<PD>::view);
  }
}

// the rendered message in static storage (only instantiated on demand,
// and only for failed parses)
template <typename PD> struct message_storage {
  static constexpr error_kind kind = classify<PD>();

  static constexpr std::string_view text() noexcept {
    if constexpr (kind == error_kind::bad_grammar_text) {
      return grammar_text<typename PD::def>::view;
    } else {
      return input_text<PD>::view;
    }
  }
  static constexpr std::size_t pos() noexcept {
    if constexpr (kind == error_kind::bad_grammar_text) {
      return PD::def::text_error_pos;
    } else {
      return static_cast<std::size_t>(PD::result.failure.at);
    }
  }

  static constexpr std::string_view grammar_problem() noexcept {
    return kind == error_kind::bad_grammar_text ? PD::def::made.text_error
                                                : PD::def::made.error_view();
  }

  template <typename Sink> static constexpr void render(Sink &s) noexcept {
    render_error(s, PD::def::view, kind, text(), pos(), PD::result.failure,
                 start_text<PD>::view, grammar_problem());
  }

  static constexpr std::size_t measure() noexcept {
    count_sink s{};
    render(s);
    return s.at;
  }
  static constexpr std::size_t length = measure();
  struct out_t {
    char content[length + 1]{};
  };
  static constexpr out_t compute() noexcept {
    out_t o{};
    repr_sink s{o.content};
    render(s);
    return o;
  }
  static constexpr out_t content = compute();
  static constexpr std::string_view view{content.content, length};
};

} // namespace detail

} // namespace ctlark

#endif
