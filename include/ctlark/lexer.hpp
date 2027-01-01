#ifndef CTLARK__LEXER__HPP
#define CTLARK__LEXER__HPP

#include "compile.hpp"
#include "machine.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// The lexer finds the next token among the terminals that the rules can use at
// this place, and among those to ignore. That is how `true` can be a name where
// a key has to come and a keyword where a value has to, as with lark's
// contextual lexer.
//
// It tries them one after the other. The one with the highest priority wins,
// then the longest match. Among equal ones it is the one that the rules want,
// then a text before a regex, then the one that the grammar names first.

namespace ctlark::detail {

/// Reads a text of at most `M` bytes.
template <typename GT, std::size_t M> struct lexer {
  const GT &g;
  std::string_view text;
  machine<GT, 24 * (M + 10), 4 * (M + 2)> matcher{g, text};

  // What find() has found: a terminal, or none.
  int best = none;
  int length = 0;

  template <typename Chart>
  constexpr void find(const Chart &chart, std::size_t at) noexcept {
    best = none;
    length = 0;
    const int byte = byte_at(text, static_cast<int>(at));
    for (int i = 0; i < chart.wanted_count; ++i) {
      match(chart, chart.wanted[i], static_cast<int>(at), byte);
    }
    for (int i = 0; i < g.ignored_count; ++i) {
      if (!chart.is_wanted(g.ignored[i])) {
        match(chart, g.ignored[i], static_cast<int>(at), byte);
      }
    }
  }

private:
  /// Tries a terminal if it can begin with this byte and isn't behind already.
  template <typename Chart>
  constexpr void match(const Chart &chart, int terminal, int at,
                       int byte) noexcept {
    const csym &symbol = g.syms[terminal];
    if (!symbol.can_begin(byte) ||
        (best != none && symbol.prio < g.syms[best].prio)) {
      return;
    }
    const int read = matcher.match(symbol.program, at) - at;
    if (read > 0 && is_better(chart, terminal, read)) {
      best = terminal;
      length = read;
    }
  }

  template <typename Chart>
  constexpr bool is_better(const Chart &chart, int a, int read) const noexcept {
    const int b = best;
    if (b == none || g.syms[a].prio != g.syms[b].prio) {
      return true; // it would not have been tried with a lower priority
    }
    if (read != length) {
      return read > length;
    }
    if (chart.is_wanted(a) != chart.is_wanted(b)) {
      return chart.is_wanted(a);
    }
    const bool a_is_text = g.syms[a].lit_off >= 0;
    if (a_is_text != (g.syms[b].lit_off >= 0)) {
      return a_is_text;
    }
    return a < b;
  }
};

} // namespace ctlark::detail

#endif
