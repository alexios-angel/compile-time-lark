#ifndef CTPARSING__LALR__HPP
#define CTPARSING__LALR__HPP

#include "lr_rules.hpp"
#include "unique_rows.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#endif

// Makes the states of the fast parser (automaton.hpp) from lr_rules.hpp.
//
// An item is a place in a production, and stands for all that has been read
// before it. A state is a set of items: all productions that the parser can be
// in, when it has read the same symbols. So each symbol leads from a state to
// one other state, which is an edge.
//
// When all of a production has been read, only some tokens can come next. They
// are found as DeRemer and Pennello do it ("Efficient Computation of LALR(1)
// Look-Ahead Sets", 1982): with a set for each edge that reads a rule, and
// links that carry these sets to others. In some grammars a state can't tell
// from the next token what to do. That choice then stays open.

namespace ctparsing::detail {

/// Reads a symbol, and goes from a state to another one.
struct lr_edge {
  int from;
  int symbol;
  int to;
  bool keeps; ///< whether the tree needs the token
};

/// A production that has been read when the parser comes to a state.
struct lr_end {
  int state;
  int production;
};

/// All tokens of a set belong to another set, too.
struct lr_link {
  int to;
  int next; ///< 1 + the next link from the same set
};

/// The memory for making the states, which belongs to somebody else.
struct lalr_room {
  rows_room states; ///< the items of each, without those that follow from them
  int *first_edge;  ///< of each state, and one more
  int *first_end;
  lr_edge *edges;
  lr_end *ends;
  // For the state that is being made: all of its items, in a chain for each
  // symbol that comes next.
  int *all;
  int *next_in_chain;
  // For each symbol:
  int *first_in_chain;
  int *last_in_chain;
  int *seen;     ///< 1 + the last state that had it
  int *expected; ///< the symbols of the state
  bool *can_be_empty;
  int *marks; ///< see has_circle
  // Sets of tokens: for each edge, and then for each end.
  std::uint64_t *sets;
  int *first_link; ///< 1 + the first one from a set
  lr_link *links;
  int *waiting; ///< sets whose links have to be followed
  bool *waits;
  int *edge_of;   ///< for each state and symbol: 1 + the edge
  int most_edges; ///< and as many ends
  int most_links;
};

struct lalr_maker : lalr_room {
  lr_rules &r;
  unique_rows states{lalr_room::states};
  int edge_count = 0;
  int end_count = 0;
  int link_count = 0;
  bool overflow = false;
  bool is_hard = false; ///< It takes too long to find out what can follow.

  constexpr lalr_maker(const lalr_room &room, lr_rules &rules) noexcept
      : lalr_room{room}, r{rules} {}

  constexpr void make() noexcept {
    states.add(0);
    states.finish();
    for (int state = 0; state < states.count && !overflow; ++state) {
      go_on_from(state);
    }
    if (!overflow) {
      find_late_tokens();
      find_empty_rules();
      link_edges();
      follow_links();
    }
  }

  constexpr int columns() const noexcept { return r.symbol_count + 1; }
  constexpr int edge_from(int state, int symbol) const noexcept {
    return edge_of[state * columns() + symbol] - 1;
  }
  /// Whether a token can come after the production of an end.
  constexpr bool can_follow(int end, int symbol) const noexcept {
    return (sets[(most_edges + end) * words() + symbol / 64] >> (symbol % 64) &
            1U) != 0;
  }

  /// Whether a parser could go on for ever without taking a token, if a wrong
  /// one comes where it has a choice. That takes a rule which can become
  /// itself, or which can begin with itself after something that is empty.
  constexpr bool can_go_in_circles() noexcept {
    return has_circle(true) || has_circle(false);
  }

private:
  /// How often the same rules are looked at to learn more about them. Few
  /// grammars need more than three rounds. Without a limit, the work could grow
  /// with the square of a grammar.
  static constexpr int most_rounds = 16;

  int all_count = 0;
  int expected_count = 0;

  // States

  constexpr void go_on_from(int state) noexcept {
    all_count = 0;
    expected_count = 0;
    first_edge[state] = edge_count;
    first_end[state] = end_count;
    for (int i = states.first[state]; i < states.first[state + 1]; ++i) {
      all[all_count++] = states.members[i];
    }
    for (int i = 0; i < all_count && !overflow; ++i) { // while it gets more
      expect(state, i);
    }
    for (int i = 0; i < expected_count && !overflow; ++i) {
      add_edge(state, expected[i]);
    }
    first_edge[state + 1] = edge_count;
    first_end[state + 1] = end_count;
  }

  /// Puts an item into the chain of its next symbol. If that is a rule, all of
  /// its productions may begin here.
  constexpr void expect(int state, int i) noexcept {
    const int symbol = r.symbols[all[i]].number;
    next_in_chain[i] = none;
    if (symbol < 0) {
      if (end_count == most_edges) {
        overflow = true;
        return;
      }
      ends[end_count++] = {state, ~symbol};
      return;
    }
    if (seen[symbol] == state + 1) {
      next_in_chain[last_in_chain[symbol]] = i;
      last_in_chain[symbol] = i;
      return;
    }
    seen[symbol] = state + 1;
    first_in_chain[symbol] = i;
    last_in_chain[symbol] = i;
    expected[expected_count++] = symbol;
    if (r.is_rule(symbol)) {
      for (int p = r.first_production[symbol];
           p < r.first_production[symbol + 1]; ++p) {
        all[all_count++] = r.productions[p].first;
      }
    }
  }

  constexpr void add_edge(int state, int symbol) noexcept {
    for (int i = first_in_chain[symbol]; i != none; i = next_in_chain[i]) {
      states.add_in_order(all[i] + 1);
    }
    const int to = states.finish();
    if (states.overflow || edge_count == most_edges) {
      overflow = true;
      return;
    }
    edge_of[state * columns() + symbol] = edge_count + 1;
    edges[edge_count++] = {state, symbol, to, false};
  }

  // Tokens that only some productions want

  /// When a token comes, it may not be clear yet which production reads it. So
  /// it is kept if one of them wants it. The others have to take it out again,
  /// and then wherever they read it.
  constexpr void find_late_tokens() noexcept {
    for (int round = 0; settle_tokens() && !is_hard; ++round) {
      is_hard = round == most_rounds;
    }
  }
  constexpr bool settle_tokens() noexcept {
    bool finds_more = false;
    for (int i = 0; i < edge_count; ++i) {
      if (!r.is_rule(edges[i].symbol)) {
        finds_more = settle_token(edges[i]) || finds_more;
      }
    }
    return finds_more;
  }
  /// Decides whether an edge keeps its token. Says whether others have to be
  /// asked again after that.
  constexpr bool settle_token(lr_edge &edge) noexcept {
    const int last = states.first[edge.to + 1];
    for (int i = states.first[edge.to]; !edge.keeps && i < last; ++i) {
      const lr_symbol &one = r.symbols[states.members[i] - 1];
      edge.keeps = !one.is_dropped || one.is_late;
    }
    bool finds_more = false;
    for (int i = states.first[edge.to]; edge.keeps && i < last; ++i) {
      lr_symbol &one = r.symbols[states.members[i] - 1];
      finds_more = finds_more || (one.is_dropped && !one.is_late);
      one.is_late = one.is_dropped;
    }
    return finds_more;
  }

  // Tokens that can come after a rule

  constexpr int words() const noexcept { return r.end_of_text / 64 + 1; }

  constexpr void find_empty_rules() noexcept {
    for (int round = 0; find_more_empty_rules() && !is_hard; ++round) {
      is_hard = round == most_rounds;
    }
  }
  /// Most rules come before those that they ask for, so this goes backwards.
  constexpr bool find_more_empty_rules() noexcept {
    bool finds_more = false;
    for (int p = r.production_count - 1; p > 0; --p) {
      const lr_production &one = r.productions[p];
      if (!can_be_empty[one.rule] && empty_from(one) == 0) {
        can_be_empty[one.rule] = true;
        finds_more = true;
      }
    }
    return finds_more;
  }
  /// How many symbols a production has before those at its end that can all be
  /// empty.
  constexpr int empty_from(const lr_production &one) const noexcept {
    int count = one.length;
    while (count > 0 && can_be_empty[r.symbols[one.first + count - 1].number]) {
      --count;
    }
    return count;
  }

  constexpr void add_link(int from, int to) noexcept {
    if (link_count == most_links) {
      overflow = true;
      return;
    }
    links[link_count++] = {to, first_link[from]};
    first_link[from] = link_count;
  }

  constexpr void link_edges() noexcept {
    for (int edge = 0; edge < edge_count && !overflow; ++edge) {
      if (r.is_rule(edges[edge].symbol)) {
        start_set(edge);
        link_productions(edge);
      }
    }
  }

  /// What the state behind an edge reads can come after the edge.
  constexpr void start_set(int edge) noexcept {
    const int state = edges[edge].to;
    for (int next = first_edge[state]; next < first_edge[state + 1]; ++next) {
      const int symbol = edges[next].symbol;
      if (!r.is_rule(symbol)) {
        add_token(edge, symbol);
      } else if (can_be_empty[symbol]) {
        add_link(next, edge);
      }
    }
    if (edges[edge].from == 0 && edges[edge].symbol == r.symbols[0].number) {
      add_token(edge, r.end_of_text);
    }
    wait_for(edge);
  }
  constexpr void add_token(int edge, int symbol) noexcept {
    sets[edge * words() + symbol / 64] |= std::uint64_t{1} << (symbol % 64);
  }

  /// What can come after a rule can come after its productions, too, and after
  /// the last rule in each of them.
  constexpr void link_productions(int edge) noexcept {
    const int rule = edges[edge].symbol;
    for (int p = r.first_production[rule]; p < r.first_production[rule + 1];
         ++p) {
      link_production(edge, p);
    }
  }
  constexpr void link_production(int edge, int production) noexcept {
    const lr_production &one = r.productions[production];
    const int empty = empty_from(one);
    int state = edges[edge].from;
    for (int i = 0; i < one.length; ++i) {
      const int symbol = r.symbols[one.first + i].number;
      const int next = edge_from(state, symbol);
      if (i + 1 >= empty && r.is_rule(symbol)) {
        add_link(edge, next);
      }
      state = edges[next].to;
    }
    int end = first_end[state];
    while (ends[end].production != production) {
      ++end;
    }
    add_link(edge, most_edges + end);
  }

  int waiting_count = 0;

  constexpr void wait_for(int set) noexcept {
    if (set < most_edges && !waits[set]) {
      waits[set] = true;
      waiting[waiting_count++] = set;
    }
  }

  constexpr void follow_links() noexcept {
    for (int steps = 0; waiting_count > 0 && !is_hard;) {
      const int from = waiting[--waiting_count];
      waits[from] = false;
      steps += 1 + follow_links_from(from);
      is_hard = steps > most_rounds * (edge_count + link_count);
    }
  }
  /// Says how many links that were.
  constexpr int follow_links_from(int set) noexcept {
    int count = 0;
    for (int i = first_link[set]; i != 0; i = links[i - 1].next) {
      if (add_set(links[i - 1].to, set)) {
        wait_for(links[i - 1].to);
      }
      ++count;
    }
    return count;
  }
  /// Adds a set to another one. Says whether that got more.
  constexpr bool add_set(int to, int from) noexcept {
    bool gets_more = false;
    for (int i = 0; i < words(); ++i) {
      std::uint64_t &word = sets[to * words() + i];
      const std::uint64_t more = sets[from * words() + i] & ~word;
      gets_more = gets_more || more != 0;
      word |= more;
    }
    return gets_more;
  }

  // Circles

  /// What is known about a rule: whether it may be in a circle, and whether
  /// one that may be comes after it and before it.
  static constexpr int is_left = 1;
  static constexpr int leads_on = 2;
  static constexpr int comes_next = 4;

  /// Whether there is a circle of rules, each of which can become the next one,
  /// or else one of rules that can begin with the next one, with something
  /// empty before it at least once. This takes away the rules that lead
  /// nowhere, and those that nothing leads to, until only circles are left and
  /// what is between them.
  constexpr bool has_circle(bool becomes) noexcept {
    for (int i = 0; i <= r.symbol_count; ++i) {
      marks[i] = is_left;
    }
    bool is_found = true;
    for (int round = 0; is_found && !is_hard; ++round) {
      is_found = false;
      for (int p = r.production_count - 1; p > 0; --p) {
        is_found = mark_next(r.productions[p], becomes) || is_found;
      }
      if (!take_away()) {
        break;
      }
      is_hard = round == most_rounds;
    }
    return is_found;
  }
  /// Marks the rule of a production, and those that it leads to. Says whether
  /// that could be a part of a circle.
  constexpr bool mark_next(const lr_production &one, bool becomes) noexcept {
    const int last = becomes ? empty_from(one) - 1 : 0;
    bool is_found = false;
    bool goes_on = marks[one.rule] % 2 != 0;
    for (int i = 0; goes_on && i < one.length; ++i) {
      const int next = r.symbols[one.first + i].number;
      if (i >= last && r.is_rule(next) && marks[next] % 2 != 0) {
        marks[one.rule] |= leads_on;
        marks[next] |= comes_next;
        is_found = is_found || becomes || i > 0;
      }
      goes_on = can_be_empty[next];
    }
    return is_found;
  }
  constexpr bool take_away() noexcept {
    bool is_changed = false;
    for (int i = 0; i <= r.symbol_count; ++i) {
      const bool stays = marks[i] == is_left + leads_on + comes_next;
      is_changed = is_changed || (marks[i] % 2 != 0 && !stays);
      marks[i] = stays ? is_left : 0;
    }
    return is_changed;
  }
};

} // namespace ctparsing::detail

#endif
