#ifndef CTLARK__EARLEY__HPP
#define CTLARK__EARLEY__HPP

#include "chart.hpp"
#include "lexer.hpp"
#include "tree_builder.hpp"
#ifndef CTLARK_IN_A_MODULE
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

/// The sizes of the memory of a parser.
struct parse_sizes {
  std::size_t symbols;   ///< of the grammar
  std::size_t registers; ///< of the machine
  std::size_t words;     ///< to remember its failures
  std::size_t slots;     ///< of its stack
  std::size_t items;     ///< of the chart
  std::size_t tokens;
  std::size_t nodes; ///< of the tree
};

/// How much memory a parser gets for a text of some length. The usual sizes are
/// enough for most texts, and much smaller than the others.
constexpr parse_sizes sizes_for(const grammar_view &g, std::size_t length,
                                bool is_usual) noexcept {
  std::size_t loops = 0; // the most that a terminal has
  for (int i = 0; i < g.code_count; ++i) {
    if (g.code[i].kind == op::whole &&
        static_cast<std::size_t>(g.code[i].b) > loops) {
      loops = static_cast<std::size_t>(g.code[i].b);
    }
  }
  const auto width = static_cast<std::size_t>(g.rhs_count);
  parse_sizes sizes{};
  sizes.symbols = static_cast<std::size_t>(g.sym_count) + 1;
  sizes.registers = registers_for(g);
  sizes.words = loops * (length + 1) / 64 + 1;
  sizes.slots = 12 * length + 256;
  sizes.items = (8 + width / 8) * length / 2 + width + 256;
  sizes.tokens = length + 1;
  sizes.nodes = 2 * length + 64;
  if (!is_usual) {
    sizes.slots *= 8;
    sizes.items += (width + 16) * (length + 2) * 2;
    sizes.nodes *= 4;
  }
  return sizes;
}

/// The memory of a parser.
struct parser_room {
  chart_room items;
  machine_room matcher;
  // For each token: its terminal, and where it is in the text.
  int *token_symbol;
  int *token_at;
  int *token_length;
  // For the tree builder:
  task *tasks;
  int *kids;
};

/// The memory of a parser while compiling.
template <const parse_sizes &Sizes> struct parser_memory {
  int at[Sizes.items]{};
  int asker[Sizes.items]{};
  int set[Sizes.items]{};
  int prev[Sizes.items]{};
  int child[Sizes.items]{};
  int link[Sizes.items]{};
  int done[Sizes.items]{};
  int older[Sizes.items]{};
  int seen[Sizes.items]{};
  int newest[Sizes.symbols]{};
  int wanted[Sizes.symbols]{};
  int number[Sizes.registers]{};
  int place[Sizes.registers]{};
  int stack[Sizes.slots]{};
  std::uint64_t dead[Sizes.words]{};
  int token_symbol[Sizes.tokens]{};
  int token_at[Sizes.tokens]{};
  int token_length[Sizes.tokens]{};
  task tasks[Sizes.nodes]{};
  int kids[Sizes.nodes]{};

  constexpr parser_room room() noexcept {
    return {{Sizes.items, at, asker, set, prev, child, link, done, older, seen,
             newest, wanted},
            {number, place, stack, Sizes.slots, dead, Sizes.words},
            token_symbol,
            token_at,
            token_length,
            tasks,
            kids};
  }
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
      case perr::overflow:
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
  rnode nodes[Nodes]{};
  int node_count = 0;
  int children[Nodes]{};
  int child_count = 0;
  int root = none;
};

/// Reads a text and makes its tree.
template <std::size_t Nodes, typename Tracer = null_tracer>
constexpr void parse_into(parse_result<Nodes> &out, const grammar_view &g,
                          std::string_view text, int start,
                          const parser_room &room,
                          Tracer *trace = nullptr) noexcept {
  parser<Tracer> p{g, text, room, trace};
  p.run(start);
  out.failure = p.failure;
  if (p.failure.kind != perr::nothing) {
    return;
  }
  tree_builder<parser<Tracer>> builder{
      p, {Nodes, room.tasks, room.kids, out.nodes, out.children}};
  out.root = builder.build(start);
  out.node_count = builder.node_count;
  out.child_count = builder.child_count;
  out.ok = !builder.overflow;
  if (builder.overflow) {
    out.failure.kind = perr::overflow;
  }
}

/// Reads a text while compiling, with memory of some sizes.
template <typename Grammar, const auto &In, const parse_sizes &Sizes,
          typename Tracer = null_tracer>
constexpr auto parse_within(int start, Tracer *trace = nullptr) noexcept {
  // the input is a ctll::fixed_string (char32_t units holding bytes)
  char bytes[In.size() + 1]{};
  for (std::size_t i = 0; i < In.size(); ++i) {
    bytes[i] = static_cast<char>(In[i]);
  }
  const auto tables = Grammar::tables; // GCC 9 would copy it for each element
  parser_memory<Sizes> memory{};
  parse_result<Sizes.nodes> made{};
  parse_into(made, tables.view(), std::string_view{bytes, In.size()}, start,
             memory.room(), trace);
  return made;
}

/// A result without the room that it doesn't use.
template <const auto &Made> constexpr auto exact_result() noexcept {
  const auto from = Made;
  parse_result<static_cast<std::size_t>(Made.node_count) + 1> to{};
  to.ok = from.ok;
  to.failure = from.failure;
  to.node_count = copy_all(from.nodes, from.node_count, to.nodes);
  to.child_count = copy_all(from.children, from.child_count, to.children);
  to.root = from.root;
  return to;
}

} // namespace ctlark::detail

#endif
