#ifndef CTLARK__LEXER__HPP
#define CTLARK__LEXER__HPP

#include "compile.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

// The lexer finds the next token among the terminals that the rules can use at
// this place, and among those to ignore. That is how `true` can be a name where
// a key has to come and a keyword where a value has to, as with lark's
// contextual lexer.
//
// It tries all of them at once. The longest match wins, and among equal ones
// the one that the rules want, then the one with the highest priority, then a
// literal, then the one that was defined first.

namespace ctlark::detail {

/// The states of the terminals' automaton that the text has reached in this
/// round, once each, and those that its next byte leads to.
template <typename GT> struct reached_states {
  int states[2][static_cast<std::size_t>(GT::lim::states)]{};
  int count[2]{};
  int mark[2][static_cast<std::size_t>(GT::lim::states)]{};
  int round = 0;

  constexpr void begin() noexcept {
    round += 2;
    count[0] = 0;
    count[1] = 0;
  }
  constexpr void next_round() noexcept {
    count[round & 1] = 0;
    ++round;
  }
  constexpr bool none() const noexcept { return count[round & 1] == 0; }

  constexpr void add(int state, int in_round) noexcept {
    const int side = in_round & 1;
    if (mark[side][state] != in_round) {
      mark[side][state] = in_round;
      states[side][count[side]++] = state;
    }
  }
};

template <typename GT> struct lexer {
  const GT &g;
  std::string_view text;

  // What find() has found: a terminal, or -1.
  int best = -1;
  int length = 0;

  reached_states<GT> reached{};
  reached_states<GT> ahead{}; // for lookaheads
  bool looks_ahead = false;

  template <typename Chart>
  constexpr void find(const Chart &chart, std::size_t at) noexcept {
    best = -1;
    length = 0;
    reached.begin();
    for (int i = 0; i < chart.wanted_count; ++i) {
      reached.add(g.syms[chart.wanted[i]].nfa_start, reached.round);
    }
    for (int i = 0; i < g.ignored_count; ++i) {
      reached.add(g.syms[g.ignored[i]].nfa_start, reached.round);
    }
    for (int read = 0; !reached.none(); ++read) {
      if (step(reached, at + static_cast<std::size_t>(read)) && read > 0) {
        take_best(chart, read);
      }
      reached.next_round();
    }
  }

private:
  /// Follows all edges from the states of this round. Says whether one of them
  /// accepts.
  constexpr bool step(reached_states<GT> &from, std::size_t at) noexcept {
    const int side = from.round & 1;
    const int byte =
        at < text.size() ? static_cast<unsigned char>(text[at]) : -1;
    bool accepts = false;
    for (int i = 0; i < from.count[side]; ++i) {
      const int state = from.states[side][i];
      accepts = accepts || g.accepts[state] != 0;
      for (int e = g.state_first_edge[state]; e >= 0; e = g.edges[e].next) {
        follow(g.edges[e], from, byte, at);
      }
    }
    return accepts;
  }

  /// `byte` is the one at `at`, or -1 at the end of the text.
  constexpr void follow(const cedge &edge, reached_states<GT> &from, int byte,
                        std::size_t at) noexcept {
    if (!edge.eps) {
      if (byte >= 0 && edge.mask.get(byte)) {
        from.add(edge.to, from.round + 1);
      }
    } else if (edge.assert_kind == 0 ||
               (edge.assert_kind == 1) == goes_on_with(edge.assert_start, at)) {
      from.add(edge.to, from.round);
    }
  }

  template <typename Chart>
  constexpr void take_best(const Chart &chart, int read) noexcept {
    const int side = reached.round & 1;
    for (int i = 0; i < reached.count[side]; ++i) {
      const int terminal = g.accepts[reached.states[side][i]] - 1;
      if (terminal >= 0 &&
          (best < 0 || read > length || is_preferred(chart, terminal, best))) {
        best = terminal;
        length = read;
      }
    }
  }

  template <typename Chart>
  constexpr bool is_preferred(const Chart &chart, int a, int b) const noexcept {
    if (chart.is_wanted(a) != chart.is_wanted(b)) {
      return chart.is_wanted(a);
    }
    if (g.syms[a].prio != g.syms[b].prio) {
      return g.syms[a].prio > g.syms[b].prio;
    }
    if (g.syms[a].keyword != g.syms[b].keyword) {
      return g.syms[a].keyword;
    }
    return a < b;
  }

  /// Whether the text at `at` begins with what a lookahead asks for.
  constexpr bool goes_on_with(int start, std::size_t at) noexcept {
    if (looks_ahead) { // a lookahead in a lookahead
      reached_states<GT> inner{};
      return reaches_end(inner, start, at);
    }
    looks_ahead = true;
    const bool found = reaches_end(ahead, start, at);
    looks_ahead = false;
    return found;
  }

  constexpr bool reaches_end(reached_states<GT> &from, int start,
                             std::size_t at) noexcept {
    from.begin();
    from.add(start, from.round);
    for (; !from.none(); ++at) {
      if (step(from, at)) {
        return true;
      }
      from.next_round();
    }
    return false;
  }
};

} // namespace ctlark::detail

#endif
