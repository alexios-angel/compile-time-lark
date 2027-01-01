#ifndef CTLARK__EARLEY__HPP
#define CTLARK__EARLEY__HPP

#include "chart.hpp"
#include "compile.hpp"
#include "lexer.hpp"
#include "tree_builder.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>
#endif

// The parser: Earley's algorithm, which takes every context-free grammar, with
// left recursion and ambiguity. The lexer (lexer.hpp) finds one token after the
// other, and only looks for those that the chart (chart.hpp) waits for. In the
// end, the chart becomes a tree (tree_builder.hpp), which lift.hpp turns into
// types.
//
// Where a text can be read in several ways, the alternative that the grammar
// lists first counts, and then the way whose first symbols are the longest.

namespace ctlark::detail {

enum class perr : std::uint8_t {
  nothing,
  lex,     // no terminal matches at this place
  parse,   // the text ends too early
  overflow // it needs more room
};

/// How many expected terminals a failure names. It counts the others.
inline constexpr int expected_cap = 12;

struct parse_failure {
  perr kind = perr::nothing;
  int at = 0;
  int expected[static_cast<std::size_t>(expected_cap)]{};
  int expected_count = 0;
  int expected_total = 0;
};

/// Traces nothing, and costs nothing. debug.hpp has one that does.
struct null_tracer {
  static constexpr bool enabled = false;
};

/// Reads a text of at most `M` bytes.
template <typename GT, std::size_t M, std::size_t Items,
          typename Tracer = null_tracer>
struct parser {
  const GT &g;
  std::string_view text;
  Tracer *trace = nullptr;

  chart<GT, Items> items{g};
  lexer<GT, M> tokens{g, text};
  int token_symbol[M + 1]{};
  int token_at[M + 1]{};
  int token_length[M + 1]{};
  int token_count = 0;
  std::size_t at = 0;
  parse_failure failure{};

  constexpr void run(int start) noexcept {
    items.begin(start);
    trace_set();
    while (!items.overflow && find_token()) {
      add_token();
      items.read(tokens.best);
      trace_set();
    }
    if (items.overflow) {
      failure.kind = perr::overflow;
    } else if (failure.kind == perr::nothing && !items.accepts()) {
      failure.kind = perr::parse;
    }
    if (failure.kind != perr::nothing) {
      describe_failure();
    }
    trace_end();
  }

  constexpr void trace_choice([[maybe_unused]] int production,
                              [[maybe_unused]] int item) const noexcept {
    if constexpr (Tracer::enabled) {
      trace->event("derive: production chosen (rule, tokens)",
                   g.name_of(g.prods[production].lhs), production,
                   items.set[item] - items.set[items.asker[item]]);
    }
  }

private:
  /// Finds the next token that the rules can use. There is none at the end of
  /// the text, or where nothing matches.
  constexpr bool find_token() noexcept {
    while (at < text.size()) {
      tokens.find(items, at);
      if (tokens.best < 0 || tokens.matcher.overflow) {
        failure.kind = tokens.matcher.overflow ? perr::overflow : perr::lex;
        return false;
      }
      if (items.is_wanted(tokens.best)) {
        return true;
      }
      trace_token("lex: skip ignored (offset, length)");
      at += static_cast<std::size_t>(tokens.length);
    }
    return false;
  }

  constexpr void add_token() noexcept {
    trace_token("lex: token (offset, length)");
    token_symbol[token_count] = tokens.best;
    token_at[token_count] = static_cast<int>(at);
    token_length[token_count++] = tokens.length;
    at += static_cast<std::size_t>(tokens.length);
  }

  constexpr void describe_failure() noexcept {
    failure.at = static_cast<int>(at);
    for (int symbol = 0; symbol < g.sym_count; ++symbol) {
      if (!g.syms[symbol].terminal || !items.is_wanted(symbol)) {
        continue;
      }
      ++failure.expected_total;
      if (failure.expected_count < expected_cap) {
        failure.expected[failure.expected_count++] = symbol;
      }
    }
  }

  constexpr void trace_set() noexcept {
    if constexpr (Tracer::enabled) {
      trace->event("earley: set closed (set, items)", {}, items.set_now,
                   items.count - items.set_begin);
    }
  }

  constexpr void trace_token([[maybe_unused]] std::string_view what) noexcept {
    if constexpr (Tracer::enabled) {
      trace->event(what, g.name_of(tokens.best), static_cast<std::int64_t>(at),
                   tokens.length);
    }
  }

  constexpr void trace_end() noexcept {
    if constexpr (Tracer::enabled) {
      const std::int64_t offset = static_cast<std::int64_t>(at);
      switch (failure.kind) {
      case perr::nothing:
        trace->event("earley: accepted (tokens)", {}, token_count);
        break;
      case perr::lex:
        trace->event("lex: no terminal matches (offset)", {}, offset);
        break;
      case perr::parse:
        trace->event("earley: rejected at the end (offset)", {}, offset);
        break;
      case perr::overflow:
        trace->event("earley: too many items (offset)", {}, offset);
        break;
      }
    }
  }
};

/// How many items a text of `length` bytes may need.
template <typename GT>
constexpr std::size_t item_room(const GT &g, std::size_t length) noexcept {
  return (static_cast<std::size_t>(g.rhs_count) + 16) * (length + 2) * 2;
}

template <std::size_t M> struct parse_result : node_list<8 * (M + 2) + 128> {
  bool ok = false;
  parse_failure failure{};
};

template <const auto &G, const auto &In, int StartSym,
          typename Tracer = null_tracer>
constexpr auto run_parse_traced(Tracer *trace = nullptr) noexcept {
  constexpr std::size_t M = In.size();
  using GT = std::remove_cv_t<std::remove_reference_t<decltype(G)>>;

  // the input is a ctll::fixed_string (char32_t units holding bytes)
  char bytes[M + 1]{};
  for (std::size_t i = 0; i < M; ++i) {
    bytes[i] = static_cast<char>(In[i]);
  }

  using reader = parser<GT, M, item_room(G, M), Tracer>;
  reader p{G, std::string_view{bytes, M}, trace};
  p.run(StartSym);

  parse_result<M> r{};
  if (p.failure.kind == perr::nothing) {
    tree_builder<reader, 8 * (M + 2) + 128> builder{p, r};
    builder.build(StartSym);
    if (builder.overflow) {
      p.failure.kind = perr::overflow;
    }
  }
  r.failure = p.failure;
  r.ok = p.failure.kind == perr::nothing;
  return r;
}

template <const auto &G, const auto &In, int StartSym>
constexpr auto run_parse() noexcept {
  return run_parse_traced<G, In, StartSym>();
}

} // namespace ctlark::detail

#endif
