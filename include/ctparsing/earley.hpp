#ifndef CTPARSING__EARLEY__HPP
#define CTPARSING__EARLEY__HPP

#include "chart.hpp"
#include "lexer.hpp"
#include "output.hpp"
#include "parse_memory.hpp"
#include "tree_builder.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#endif

// The parser: Earley's algorithm, which takes every context-free grammar, with
// left recursion and ambiguity. The lexer (lexer.hpp) finds one token after the
// other, and only looks for those that the chart (chart.hpp) waits for. In the
// end, the chart becomes a tree (tree_builder.hpp), which lift.hpp turns into
// types.
//
// Where a text can be read in several ways, the alternative that the grammar
// lists first counts, and then the way whose first symbols are the longest.

namespace ctparsing::detail {

enum class perr : std::uint8_t {
  nothing,
  lex,      // no terminal matches at this place
  parse,    // the text ends too early
  overflow, // it needs more room
  no_start  // the grammar doesn't have the start rule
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

template <typename Tracer = null_tracer> struct parser {
  const grammar_view &g;
  std::string_view text;
  Tracer *trace;

  chart items;
  lexer tokens;
  int *token_symbol;
  int *token_at;
  int *token_length;
  int token_count = 0;
  std::size_t at = 0;
  parse_failure failure{};

  constexpr parser(const grammar_view &tables, std::string_view of,
                   const parser_room &room, Tracer *tracer = nullptr) noexcept
      : g{tables}, text{of}, trace{tracer}, items{g, room.items},
        tokens{g, of, room.matcher}, token_symbol{room.token_symbol},
        token_at{room.token_at}, token_length{room.token_length} {}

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
      default:
        trace->event("earley: too many items (offset)", {}, offset);
        break;
      }
    }
  }
};

/// What a parser makes of a text.
template <std::size_t Nodes> struct parse_result {
  bool ok = false;
  parse_failure failure{};
  stored_node nodes[Nodes]{};
  int node_count = 0;

  constexpr int root() const noexcept { return node_count - 1; }
};

/// Reads a text and makes its tree, in `nodes` and with the memory of `tree`.
template <std::size_t Nodes, typename Tracer = null_tracer>
constexpr void parse_into(parse_result<Nodes> &out, const grammar_view &g,
                          std::string_view text, int start,
                          const parser_room &room, const tree_room &tree,
                          Tracer *trace = nullptr) noexcept {
  parser<Tracer> p{g, text, room, trace};
  p.run(start);
  out.failure = p.failure;
  if (p.failure.kind != perr::nothing) {
    return;
  }
  tree_builder<parser<Tracer>> builder{p, tree};
  builder.build();
  out.node_count = builder.node_count;
  out.ok = !builder.overflow;
  if (builder.overflow) {
    out.failure.kind = perr::overflow;
  }
}

/// Reads a text while compiling, with memory of some sizes.
template <typename Grammar, const auto &In, const parse_sizes &Sizes,
          typename Tracer = null_tracer>
constexpr auto parse_within(int start, Tracer *trace = nullptr) noexcept {
  // GCC 9 would copy a constant for each element that it reads of it.
  const auto text = bytes_of<In>::made;
  const auto tables = Grammar::tables;
  parser_memory<Sizes> memory{};
  parse_result<Sizes.nodes> made{};
  parse_into(made, tables.view(), text.view(), start, memory.room(),
             memory.tree(made.nodes), trace);
  return made;
}

/// A result without the room that it doesn't use.
template <const auto &Made> constexpr auto exact_result() noexcept {
  const auto from = Made;
  parse_result<static_cast<std::size_t>(Made.node_count) + 1> to{};
  to.ok = from.ok;
  to.failure = from.failure;
  to.node_count = copy_all(from.nodes, from.node_count, to.nodes);
  return to;
}

} // namespace ctparsing::detail

#endif
