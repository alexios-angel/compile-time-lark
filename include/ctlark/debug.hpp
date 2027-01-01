#ifndef CTLARK__DEBUG__HPP
#define CTLARK__DEBUG__HPP

// Tools for debugging constexpr parses. Include order matters: this
// header is included at the END of ctlark.hpp because it builds on the
// grammar_def/parse_def machinery defined there.
//
//   debug::traced_parse<grammar, input>()  - rerun the parse with a
//       recording trace log. It is a plain constexpr function, so the
//       SAME call also runs at runtime: call it from main() to step
//       through the parser under a debugger (or stream the trace live
//       with CTLARK_DEBUG_STDERR) on exactly the input that fails at
//       compile time.
//   debug::parse_runtime<grammar>(text)    - parse a RUNTIME string
//       against the compile-time tables; iterate on inputs without
//       recompiling.
//   debug::dump_tokens<grammar, input>()   - the lexed token stream as
//       a static string (up to the first error, if any).
//   debug::dump_grammar<grammar>()         - the lowered terminals and
//       productions, i.e. what the Earley parser actually runs.

#include "../ctlark.hpp"

#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#ifdef CTLARK_DEBUG_STDERR
#include <cstdio>
#endif
#endif

namespace ctlark::debug {

namespace detail {

using namespace ctlark::detail;

// runtime-vs-constexpr detection, usable from C++17
constexpr bool constant_evaluated() noexcept {
#if defined(__cpp_lib_is_constant_evaluated)
  return std::is_constant_evaluated();
#elif defined(__GNUC__) || defined(__clang__)
  return __builtin_is_constant_evaluated();
#elif defined(_MSC_VER) && _MSC_VER >= 1925
  return __builtin_is_constant_evaluated();
#else
  return true; // unknown: assume constexpr, never attempt runtime I/O
#endif
}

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
  constexpr void put_num(std::int64_t v) noexcept {
    if (v < 0) {
      put("-");
      v = -v;
    }
    char d[20]{};
    std::size_t n = 0;
    do {
      d[n++] = static_cast<char>('0' + v % 10);
      v /= 10;
    } while (v > 0);
    while (n > 0) {
      put(std::string_view{&d[--n], 1});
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
      put_num(a);
    }
    if (b != no_value) {
      put(" ");
      put_num(b);
    }
    put("\n");
#ifdef CTLARK_DEBUG_STDERR
    if (!detail::constant_evaluated()) {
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

CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT input,
                      CTLARK_STRING_INPUT start = default_start_rule,
                      std::size_t Cap = 4096>
constexpr traced_result<Cap> traced_parse() noexcept {
  using pd = ctlark::detail::parse_def<grammar, input, start>;
  traced_result<Cap> r{};
  if constexpr (!pd::def::text_ok) {
    r.error.kind = error_kind::bad_grammar_text;
    r.log.event("grammar: the grammar text is not valid Lark");
  } else if constexpr (!pd::def::ok) {
    r.error.kind = error_kind::bad_grammar;
    r.log.event("grammar: not usable:", ctlark::grammar_error<grammar>());
  } else if constexpr (pd::start_sym < 0) {
    r.error.kind = error_kind::no_start_rule;
    r.log.event("grammar: the start rule is not defined");
  } else {
    const auto pr = ctlark::detail::parse_within<
        typename pd::def, pd::in,
        ctlark::detail::best_attempt<typename pd::def, pd::in,
                                     pd::start_sym>::sizes>(pd::start_sym,
                                                            &r.log);
    r.ok = pr.ok;
    if (!pr.ok) {
      // rebuild the input characters locally so this path also
      // works when the whole call runs at runtime
      char buf[pd::in.size() + 1]{};
      for (std::size_t i = 0; i < pd::in.size(); ++i) {
        buf[i] = static_cast<char>(pd::in[i]);
      }
      r.error = detail::info_of(pd::def::view, pr.failure,
                                std::string_view{buf, pd::in.size()});
      // the string_views in error.expected point into the static
      // grammar tables, never into buf, so returning them is fine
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

/// The memory of a parser on the heap. That of the tree builder is missing.
struct heap_memory {
  std::vector<int> numbers;
  std::vector<std::uint64_t> dead;
  parser_room room{};

  explicit heap_memory(const parse_sizes &sizes)
      : numbers(9 * sizes.items + 2 * sizes.symbols + 2 * sizes.registers +
                sizes.slots + 3 * sizes.tokens),
        dead(sizes.words) {
    int *next = numbers.data();
    const auto take = [&next](std::size_t count) {
      int *const first = next;
      next += count;
      return first;
    };
    chart_room &items = room.items;
    items.items = sizes.items;
    for (int **array :
         {&items.at, &items.asker, &items.set, &items.prev, &items.child,
          &items.link, &items.done, &items.older, &items.seen}) {
      *array = take(sizes.items);
    }
    items.newest = take(sizes.symbols);
    items.wanted = take(sizes.symbols);
    room.matcher = {take(sizes.registers), take(sizes.registers),
                    take(sizes.slots),     sizes.slots,
                    dead.data(),           sizes.words};
    room.token_symbol = take(sizes.tokens);
    room.token_at = take(sizes.tokens);
    room.token_length = take(sizes.tokens);
  }
};

/// Gives false when it needs more memory.
inline bool run_on_heap(runtime_result &out, const grammar_view &g,
                        std::string_view in, int start, bool is_usual) {
  const heap_memory memory{sizes_for(g, in.size(), is_usual)};
  parser<> p{g, in, memory.room};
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

CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, std::size_t MaxTokens = 1024>
runtime_result parse_runtime(std::string_view in,
                             std::string_view start_rule = "start") {
  using gd = ctlark::detail::grammar_def<grammar>;
  runtime_result r{};
  if constexpr (!gd::text_ok) {
    r.error.kind = error_kind::bad_grammar_text;
    return r;
  } else if constexpr (!gd::ok) {
    r.error.kind = error_kind::bad_grammar;
    return r;
  } else {
    const ctlark::detail::grammar_view &g = gd::view;
    const int start_sym = g.find_rule(start_rule);
    if (start_sym < 0) {
      r.error.kind = error_kind::no_start_rule;
      return r;
    }
    if (in.size() > MaxTokens) {
      r.error.kind = error_kind::overflow;
      return r;
    }
    if (!detail::run_on_heap(r, g, in, start_sym, true)) {
      detail::run_on_heap(r, g, in, start_sym, false);
    }
    return r;
  }
}

// --- dump_tokens: the lexed token stream as a static string

namespace detail {

// lex the input without extracting a tree (its own instantiation, so
// asking for a token dump does not disturb the cached parse)
template <typename PD> struct tokens_storage {
  template <typename Sink> static constexpr void render(Sink &s) noexcept {
    const grammar_view &g = PD::def::view;
    const std::string_view in = input_text<PD>::view;
    parser_memory<best_attempt<typename PD::def, PD::in, PD::start_sym>::sizes>
        memory{};
    parser<> p{g, in, memory.room()};
    p.run(PD::start_sym);
    // Also those before a failure.
    for (int i = 0; i < p.token_count; ++i) {
      const auto offset = static_cast<std::size_t>(p.token_at[i]);
      const auto size = static_cast<std::size_t>(p.token_length[i]);
      s.put(g.name_of(p.token_symbol[i]));
      s.put(" '");
      s.put_escaped(in.substr(offset, size));
      s.put("' @");
      put_uint(s, offset);
      s.put("..");
      put_uint(s, offset + size);
      s.put("\n");
    }
    if (p.failure.kind != perr::nothing) {
      s.put("! ");
      s.put(to_string(kind_of(p.failure.kind)));
      s.put(" at offset ");
      put_uint(s, static_cast<std::size_t>(p.failure.at));
      s.put("\n");
    }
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

CTLL_EXPORT template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT input,
                      CTLARK_STRING_INPUT start = default_start_rule>
constexpr std::string_view dump_tokens() noexcept {
  using pd = ctlark::detail::parse_def<grammar, input, start>;
  if constexpr (!pd::def::ok) {
    return ctlark::grammar_error<grammar>();
  } else if constexpr (pd::start_sym < 0) {
    return "ctlark: the start rule is not defined in the grammar";
  } else {
    return detail::tokens_storage<pd>::view;
  }
}

// --- dump_grammar: the lowered terminals and productions

namespace detail {

template <typename GD> struct grammar_storage {
  template <typename Sink> static constexpr void render(Sink &s) noexcept {
    const grammar_view &g = GD::view;
    for (int t = 0; t < g.sym_count; ++t) {
      if (!g.syms[t].terminal) {
        continue;
      }
      s.put("terminal ");
      s.put(g.name_of(t));
      if (term_is_literal(g, t)) {
        s.put(" '");
        s.put_escaped(g.pool_view(g.syms[t].lit_off, g.syms[t].lit_len));
        s.put("'");
      }
      if (g.syms[t].prio != 0) {
        s.put(" .");
        const int prio = g.syms[t].prio;
        if (prio < 0) {
          s.put("-");
        }
        put_uint(s, static_cast<std::size_t>(prio < 0 ? -prio : prio));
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
      if (pr.alias_off >= 0) {
        s.put(" -> ");
        s.put(g.pool_view(pr.alias_off, pr.alias_len));
      }
      s.put("\n");
    }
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

CTLL_EXPORT template <CTLARK_STRING_INPUT grammar>
constexpr std::string_view dump_grammar() noexcept {
  using gd = ctlark::detail::grammar_def<grammar>;
  if constexpr (!gd::ok) {
    return ctlark::grammar_error<grammar>();
  } else {
    return detail::grammar_storage<gd>::view;
  }
}

} // namespace ctlark::debug

#endif
