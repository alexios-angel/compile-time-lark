#ifndef CTPARSING__DEBUG__HPP
#define CTPARSING__DEBUG__HPP

// Tools for debugging constexpr parses. Include order matters: this
// header is included at the END of ctparsing.hpp because it builds on the
// grammar_def/parse_def machinery defined there.
//
//   debug::traced_parse<grammar, input>()  - rerun the parse with a
//       recording trace log. It is a plain constexpr function, so the
//       SAME call also runs at runtime: call it from main() to step
//       through the parser under a debugger (or stream the trace live
//       with CTPARSING_DEBUG_STDERR) on exactly the input that fails at
//       compile time.
//   debug::parse_runtime<grammar>(text)    - parse a RUNTIME string
//       against the compile-time tables; iterate on inputs without
//       recompiling.
//   debug::dump_tokens<grammar, input>()   - the lexed token stream as
//       a static string (up to the first error, if any).
//   debug::dump_grammar<grammar>()         - the lowered terminals and
//       productions, i.e. what the Earley parser actually runs.

#include "../ctparsing.hpp"

#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#ifdef CTPARSING_DEBUG_STDERR
#include <cstdio>
#endif
#endif

namespace ctparsing::debug {

namespace detail {

using namespace ctparsing::detail;

} // namespace detail

// --- the trace log: a flat text of one line per parser event

CTLL_EXPORT template <std::size_t Cap = 4096> struct trace_log {
  static constexpr bool enabled = true;
  static constexpr std::int64_t no_value = -1;

  char buf[Cap]{};
  std::size_t len = 0;
  int events = 0;
  bool truncated = false;

  constexpr void put(std::string_view s) noexcept {
    for (const char c : s) {
      if (len + 1 < Cap) {
        buf[len++] = c;
      } else {
        truncated = true;
      }
    }
  }
  constexpr void event(std::string_view stage, std::string_view what = {},
                       std::int64_t a = no_value,
                       std::int64_t b = no_value) noexcept {
    ++events;
    const std::size_t start = len;
    put(stage);
    if (!what.empty()) {
      put(" ");
      put(what);
    }
    if (a != no_value) {
      put(" ");
      ctparsing::detail::put_number(*this, a);
    }
    if (b != no_value) {
      put(" ");
      ctparsing::detail::put_number(*this, b);
    }
    put("\n");
#ifdef CTPARSING_DEBUG_STDERR
    if (!ctparsing::detail::is_constant_evaluated()) {
      std::fwrite(buf + start, 1, len - start, stderr);
    }
#else
    (void)start;
#endif
  }
  constexpr std::string_view view() const noexcept {
    return std::string_view{buf, len};
  }
};

// --- traced_parse: the parse, narrated

CTLL_EXPORT template <std::size_t Cap> struct traced_result {
  bool ok = false;
  error_info_t error{};
  trace_log<Cap> log{};
};

CTLL_EXPORT template <
    CTPARSING_STRING_INPUT grammar, CTPARSING_STRING_INPUT input,
    CTPARSING_STRING_INPUT start = default_start_rule, std::size_t Cap = 4096>
constexpr traced_result<Cap> traced_parse() noexcept {
  using pd = ctparsing::detail::parse_def<grammar, input, start>;
  traced_result<Cap> r{};
  if constexpr (!pd::def::text_ok) {
    r.error.kind = error_kind::bad_grammar_text;
    r.log.event("grammar: the grammar text is not valid Lark");
  } else if constexpr (!pd::def::ok) {
    r.error.kind = error_kind::bad_grammar;
    r.log.event("grammar: not usable:", ctparsing::grammar_error<grammar>());
  } else if constexpr (pd::start_sym < 0) {
    r.error.kind = error_kind::no_start_rule;
    r.log.event("grammar: the start rule is not defined");
  } else {
    const auto pr = ctparsing::detail::parse_within<
        typename pd::def, pd::in,
        ctparsing::detail::best_attempt<typename pd::def, pd::in,
                                        pd::start_sym>::sizes>(pd::start_sym,
                                                               &r.log);
    r.ok = pr.ok;
    if (!pr.ok) {
      r.error = detail::info_of(pd::def::view, pr.failure,
                                detail::bytes_of<pd::in>::view);
    }
  }
  return r;
}

// --- parse_runtime: runtime input, compile-time grammar
//
// Recognition only (lexing + Earley); the tree-shaping stage that
// parse<>() adds cannot fail on a recognized input.
// Inputs longer than MaxTokens bytes report overflow. The chart lives on
// the heap - this is not constexpr, on purpose.

CTLL_EXPORT struct runtime_token {
  std::string_view name;  // terminal name in the grammar tables
  std::string_view value; // the matched span of the input
  std::size_t offset = 0;
};

CTLL_EXPORT struct runtime_result {
  bool ok = false;
  error_info_t error{};
  std::vector<runtime_token> tokens{};
};

namespace detail {

/// Gives false when it needs more memory. A template only so that nobody pays
/// for it who doesn't use it.
template <typename Result>
bool run_on_heap(Result &out, const grammar_view &g, std::string_view in,
                 int start, int level) {
  const parse_sizes sizes = sizes_for(g, in.size(), level);
  heap_memory<int> memory{sizes};
  parser<> p{g, in, memory.room(sizes)};
  p.run(start);
  out.error = info_of(g, p.failure, in);
  out.ok = out.error.ok();
  for (int i = 0; out.ok && i < p.token_count; ++i) {
    const auto offset = static_cast<std::size_t>(p.token_at[i]);
    const auto size = static_cast<std::size_t>(p.token_length[i]);
    out.tokens.push_back(runtime_token{g.name_of(p.token_symbol[i]),
                                       in.substr(offset, size), offset});
  }
  return out.error.kind != error_kind::overflow;
}

} // namespace detail

CTLL_EXPORT template <CTPARSING_STRING_INPUT grammar,
                      std::size_t MaxTokens = 1024>
runtime_result parse_runtime(std::string_view in,
                             std::string_view start_rule = "start") {
  using gd = ctparsing::detail::grammar_def<grammar>;
  runtime_result r{};
  if constexpr (!gd::text_ok) {
    r.error.kind = error_kind::bad_grammar_text;
    return r;
  } else if constexpr (!gd::ok) {
    r.error.kind = error_kind::bad_grammar;
    return r;
  } else {
    const ctparsing::detail::grammar_view &g = gd::view;
    const int start_sym = g.find_rule(start_rule);
    if (start_sym < 0) {
      r.error.kind = error_kind::no_start_rule;
      return r;
    }
    if (in.size() > MaxTokens) {
      r.error.kind = error_kind::overflow;
      return r;
    }
    int level = 0;
    while (!detail::run_on_heap(r, g, in, start_sym, level) &&
           level < detail::last_level) {
      ++level;
    }
    return r;
  }
}

// --- dump_tokens: the lexed token stream as a static string

namespace detail {

// lex the input without extracting a tree (its own instantiation, so
// asking for a token dump does not disturb the cached parse)
template <typename PD> struct tokens_writer {
  template <typename Sink> static constexpr void write(Sink &s) {
    const grammar_view &g = PD::def::view;
    const std::string_view in = bytes_of<PD::in>::view;
    parser_memory<best_attempt<typename PD::def, PD::in, PD::start_sym>::sizes>
        memory{};
    parser<> p{g, in, memory.room()};
    p.run(PD::start_sym);
    // Also those before a failure.
    for (int i = 0; i < p.token_count; ++i) {
      const auto offset = static_cast<std::size_t>(p.token_at[i]);
      const auto size = static_cast<std::size_t>(p.token_length[i]);
      s.put(g.name_of(p.token_symbol[i]));
      s.put(" ");
      put_quoted(s, in.substr(offset, size));
      s.put(" @");
      put_number(s, p.token_at[i]);
      s.put("..");
      put_number(s, p.token_at[i] + p.token_length[i]);
      s.put("\n");
    }
    if (p.failure.kind != perr::nothing) {
      s.put("! ");
      s.put(to_string(kind_of(p.failure.kind)));
      s.put(" at offset ");
      put_number(s, p.failure.at);
      s.put("\n");
    }
  }
};

} // namespace detail

CTLL_EXPORT template <CTPARSING_STRING_INPUT grammar,
                      CTPARSING_STRING_INPUT input,
                      CTPARSING_STRING_INPUT start = default_start_rule>
constexpr std::string_view dump_tokens() noexcept {
  using pd = ctparsing::detail::parse_def<grammar, input, start>;
  if constexpr (!pd::def::ok) {
    return ctparsing::grammar_error<grammar>();
  } else if constexpr (pd::start_sym < 0) {
    return "ctparsing: the start rule is not defined in the grammar";
  } else {
    return detail::written<detail::tokens_writer<pd>>::view;
  }
}

// --- dump_grammar: the lowered terminals and productions

namespace detail {

template <typename GD> struct grammar_writer {
  template <typename Sink> static constexpr void write(Sink &s) {
    const grammar_view &g = GD::view;
    for (int t = 0; t < g.sym_count; ++t) {
      if (!g.syms[t].terminal) {
        continue;
      }
      s.put("terminal ");
      s.put(g.name_of(t));
      if (term_is_literal(g, t)) {
        s.put(" ");
        put_quoted(s, g.pool_view(g.syms[t].lit_off, g.syms[t].lit_len));
      }
      if (g.syms[t].prio != 0) {
        s.put(" .");
        put_number(s, g.syms[t].prio);
      }
      if (g.syms[t].ignored) {
        s.put(" %ignore");
      }
      s.put("\n");
    }
    for (int p = 0; p < g.prod_count; ++p) {
      const auto &pr = g.prods[p];
      s.put(g.name_of(pr.lhs));
      s.put(":");
      for (int i = 0; i < pr.rhs_len; ++i) {
        s.put(" ");
        s.put(g.name_of(g.rhs_pool[pr.rhs_off + i]));
      }
      put_times(s, " None", static_cast<std::size_t>(pr.nones));
      if (pr.alias_off >= 0) {
        s.put(" -> ");
        s.put(g.pool_view(pr.alias_off, pr.alias_len));
      }
      s.put("\n");
    }
  }
};

} // namespace detail

CTLL_EXPORT template <CTPARSING_STRING_INPUT grammar>
constexpr std::string_view dump_grammar() noexcept {
  using gd = ctparsing::detail::grammar_def<grammar>;
  if constexpr (!gd::ok) {
    return ctparsing::grammar_error<grammar>();
  } else {
    return detail::written<detail::grammar_writer<gd>>::view;
  }
}

} // namespace ctparsing::debug

#endif
