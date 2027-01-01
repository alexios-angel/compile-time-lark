#ifndef CTPARSING__DFA__HPP
#define CTPARSING__DFA__HPP

#include "automaton.hpp"
#include "run_once.hpp"
#include "unique_rows.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#endif

// Makes the states of the fast lexer (automaton.hpp) from the programs of the
// terminals.
//
// A place is where a program takes a character, and the ways behind it are the
// places that can come next. They are in the order in which Python tries them.
// A state is a row of places: all where the terminals can be when they have
// taken the same characters. The first one of a terminal that comes to the end
// of its program wins over all that Python would try later, so those are left
// out. That is how a state knows which match is the right one.
//
// Some programs ask for more than a state can know, for instance what comes
// next or what a group has taken. Those terminals stay with the machine.

CTPARSING_RUN_ONCE_BEGIN
namespace ctparsing::detail {

/// Where a program takes a character.
struct lex_place {
  int terminal;
  int ways;        ///< the number of its list, or ~the only place that is next
  class_set takes; ///< the classes of these characters
};

/// What comes next.
struct lex_way {
  int to;   ///< a place, or `match_end`
  int look; ///< the look that the character before has to fit, or none
};
inline constexpr int match_end = -1;

/// Some classes lead from a state to another one.
struct lex_edge {
  int from;
  int to;
  class_set with;
};

/// The memory for making the states, which belongs to somebody else.
struct dfa_room {
  rows_room states;    ///< see lexer_maker::end_row
  std::uint32_t *rows; ///< the table that comes out of this
  byte_run *runs;      ///< and its runs,
  class_set *run_sets; ///< each with its classes
  lex_edge *edges;
  std::uint32_t *cell_to; ///< what leads to each state
  // For each part of a program:
  int *place_of; ///< its first place
  int *list_of;  ///< 1 + the list of ways from it. After those of all parts
                 ///< come the ones from the end of each.
  int *seen;     ///< the last walk that came by
  int *waiting;  ///< parts from which a walk has to go on
  // Places and ways
  lex_place *places;
  int *last_row; ///< the last row that a place was added to
  int *first_way;
  lex_way *ways;
  int *
      first_list; ///< of each terminal: the places that it begins with, or none
  int most_numbers; ///< in the table
  int most_runs;
  int most_edges;
  int most_places;
  int most_ways; ///< and as many lists
};

/// How many rounds of a loop can be counted by states.
inline constexpr int most_counted = 64;

struct lexer_maker : dfa_room {
  /// The first state is always there: nothing matches any more.
  static constexpr int dead = 0;

  const grammar_view &g;
  const int *symbol_of; ///< the symbol of each terminal for the parser, or 0
  char_classes classes{g};
  unique_rows states{dfa_room::states};
  int width = 0; ///< of a row in the table
  int row_count = 0;
  int run_count = 0;
  int edge_count = 0;
  int place_count = 0;
  int way_count = 0;
  int list_count = 0;
  bool overflow = false;

  constexpr lexer_maker(const dfa_room &room, const grammar_view &tables,
                        const int *symbols) noexcept
      : dfa_room{room}, g{tables}, symbol_of{symbols} {}

  /// Makes the places and ways of all programs.
  constexpr void begin() noexcept {
    classes.make();
    width = automaton_view::first_class + classes.count;
    states.add(0);
    states.finish();
    for (int i = 0; i < g.sym_count && !overflow; ++i) {
      if (g.syms[i].terminal && g.syms[i].program >= 0) {
        first_list[i] = is_regular(g.syms[i].program) ? make_ways(i) : none;
      }
    }
    overflow = overflow || classes.overflow;
  }

  // A state for the begin of a token

  constexpr bool is_regular_terminal(int terminal) const noexcept {
    return first_list[terminal] != none;
  }
  constexpr void begin_state() noexcept { begin_row(); }
  /// Adds a terminal that can match here. Some are only here to be ignored.
  constexpr void add_terminal(int terminal, bool is_wanted) noexcept {
    const int list = first_list[terminal];
    for (int i = first_way[list]; i < first_way[list + 1]; ++i) {
      add_place(ways[i].to, is_wanted); // No token is empty, so it is a place.
    }
  }
  /// Gives where its row begins in the table.
  constexpr int end_state() noexcept { return end_row() * width; }

  /// Makes all states that follow from those that are there.
  constexpr void go_on() noexcept {
    for (int i = dead + 1; i < states.count && !overflow; ++i) {
      go_on_from(i);
    }
    for (int i = 0; i < edge_count && !overflow; ++i) {
      write_edge(edges[i]);
    }
    row_count = states.count;
  }

  /// Makes one row of the first ones, which stands for each of them: where one
  /// of them goes on, this row goes to the same place. Gives where it begins,
  /// or none if two of them go to different places.
  ///
  /// It can find a token that the parser doesn't want. There the row that it
  /// stands for would have found nothing, and the text is as wrong as that.
  constexpr int join_rows(int first_states) noexcept {
    const int joined = row_count * width;
    if (overflow || joined + width > most_numbers) {
      return none;
    }
    for (int i = (dead + 1) * width; i < first_states * width; ++i) {
      std::uint32_t &cell = rows[joined + i % width];
      if (cell != 0 && rows[i] != 0 && cell != rows[i]) {
        return none;
      }
      cell |= rows[i];
    }
    ++row_count;
    return joined;
  }

private:
  // Programs

  constexpr bool is_regular(int root) const noexcept {
    bool all = true;
    for (int i = root - 1; all && i >= 0 && g.code[i].kind != op::whole; --i) {
      all = is_possible(i);
    }
    return all;
  }

  /// Whether states can do what a part does.
  constexpr bool is_possible(int i) const noexcept {
    const part &me = g.code[i];
    switch (me.kind) {
    case op::text:
    case op::one_of:
    case op::either:
    case op::branch:
    case op::group:
    case op::back: // in a look, which says more
      return true;
    case op::loop:
      return !me.has(possessive) &&
             (me.has(simple) ? (me.b < 0 ? me.a : me.b) <= most_counted
                             : me.a <= 1 && (me.b < 0 || me.b == 1));
    case op::look:
      return me.has(behind) && looks_at_one(i);
    default:
      return false;
    }
  }
  /// Whether a look at what comes before looks at one character.
  constexpr bool looks_at_one(int i) const noexcept {
    const part &back = g.code[g.code[i].first];
    if (back.kind != op::back || back.a != 1 || back.next < 0) {
      return false;
    }
    const part &one = g.code[back.next];
    return one.next == ~i &&
           (one.kind == op::one_of ||
            (one.kind == op::text &&
             read_character(g.pool_view(one.a, one.b), 0).size == one.b));
  }

  /// Makes the places of a terminal and the ways between them. Gives the list
  /// of those that it begins with, or none if that takes more than states.
  constexpr int make_ways(int terminal) noexcept {
    const int root = g.syms[terminal].program;
    int part = root;
    while (part > 0 && g.code[part - 1].kind != op::whole) {
      --part;
      make_places(part, terminal);
    }
    looks_twice = false;
    const int begin = list_from(g.code[root].first);
    bool is_possible = !overflow;
    for (int i = first_way[begin]; is_possible && i < first_way[begin + 1];
         ++i) {
      is_possible = ways[i].look == none;
    }
    for (; is_possible && part < root && !overflow; ++part) {
      link_places(part);
    }
    return is_possible && !looks_twice ? begin : none;
  }

  constexpr void add_new_place(int terminal, const class_set &takes) noexcept {
    if (place_count == most_places) {
      overflow = true;
      return;
    }
    places[place_count++] = {terminal, none, takes};
  }

  constexpr void make_places(int i, int terminal) noexcept {
    const part &me = g.code[i];
    place_of[i] = place_count;
    if (me.kind == op::text) {
      const std::string_view text = g.pool_view(me.a, me.b);
      for (int at = 0; at < me.b && !overflow;) {
        const character one = read_character(text, at);
        add_new_place(terminal, classes.of_letter(one.code, me));
        at += one.size;
      }
    } else if (me.kind == op::one_of) {
      add_new_place(terminal, classes.of_set(me.a, me.has(folds)));
    } else if (me.kind == op::loop && me.has(simple)) {
      // One for each round that has to be counted.
      const part &one = g.code[me.first];
      const class_set takes = classes.of_set(one.a, one.has(folds));
      for (int n = rounds_of(me); n > 0 && !overflow; --n) {
        add_new_place(terminal, takes);
      }
    }
  }
  static constexpr int rounds_of(const part &loop) noexcept {
    return loop.b >= 0 ? loop.b : loop.a > 1 ? loop.a : 1;
  }

  /// Says what comes behind each place of a part.
  constexpr void link_places(int i) noexcept {
    const part &me = g.code[i];
    const int first = place_of[i];
    if (me.next < 0 &&
        (g.code[~me.next].has(simple) || g.code[~me.next].kind == op::look)) {
      return; // no walk comes to what is inside of these
    }
    if (me.kind == op::text) {
      const int last = last_place_of(i);
      for (int at = first; at < last; ++at) {
        places[at].ways = ~(at + 1);
      }
      places[last].ways = list_from(me.next);
    } else if (me.kind == op::one_of) {
      places[first].ways = list_from(me.next);
    } else if (me.kind == op::loop && me.has(simple)) {
      for (int n = 1; n <= rounds_of(me); ++n) {
        places[first + n - 1].ways = begin_list();
        wait(go_round(i, n));
        walk();
        end_list();
      }
    }
  }
  constexpr int last_place_of(int text) const noexcept {
    const std::string_view all = g.pool_view(g.code[text].a, g.code[text].b);
    int last = place_of[text] - 1;
    for (int at = 0; at < g.code[text].b; ++last) {
      at += read_character(all, at).size;
    }
    return last;
  }

  // A walk from one place to all that can come next. This goes the ways of the
  // machine (machine.hpp) without a text. It goes on from the part to enter
  // next, or from the end of ~the part. Numbers behind those of all parts stand
  // for places.

  static constexpr int arrived = 0x7FFFFFFF;
  int walk_count = 0;
  int waiting_count = 0;
  int look = none;          ///< the one that the walk has gone through
  bool looks_twice = false; ///< there was a walk through two of them

  constexpr int begin_list() noexcept {
    ++walk_count;
    look = none;
    return list_count;
  }
  constexpr void end_list() noexcept {
    if (list_count + 1 >= most_ways) {
      overflow = true;
      return;
    }
    first_way[++list_count] = way_count;
  }
  constexpr void add_way(int to) noexcept {
    if (way_count == most_ways) {
      overflow = true;
      return;
    }
    ways[way_count++] = {to, look};
  }

  /// The list of all ways from a part, or from the end of one. Each is made
  /// once.
  constexpr int list_from(int where) noexcept {
    int &known = list_of[where >= 0 ? where : g.code_count + ~where];
    if (known == 0) {
      known = 1 + begin_list();
      wait(where);
      walk();
      end_list();
    }
    return known - 1;
  }

  constexpr void wait(int where) noexcept {
    waiting[waiting_count++] = where;
    waiting[waiting_count++] = look;
  }
  constexpr void walk() noexcept {
    while (waiting_count > 0 && !overflow) {
      look = waiting[--waiting_count];
      int where = waiting[--waiting_count];
      while (where != arrived) {
        where = where >= 0 ? enter(where) : leave(~where);
      }
    }
  }
  /// Goes one way now and the other one later. A lazy loop ends first.
  constexpr int one_or_other(const part &loop, int inside,
                             int behind_it) noexcept {
    wait(loop.has(lazy) ? inside : behind_it);
    return loop.has(lazy) ? behind_it : inside;
  }

  /// Whether the walk has come by already. What it finds behind a look counts
  /// only for some characters, so it may come again without one.
  constexpr bool was_here(int i) const noexcept {
    return seen[i] == walk_count * 2 ||
           (look != none && seen[i] == walk_count * 2 + 1);
  }
  constexpr void mark(int i) noexcept {
    seen[i] = walk_count * 2 + (look != none ? 1 : 0);
  }

  constexpr int enter(int i) noexcept {
    if (i >= g.code_count) {
      add_way(i - g.code_count);
      return arrived;
    }
    if (was_here(i)) {
      return arrived;
    }
    const part &me = g.code[i];
    mark(i);
    switch (me.kind) {
    case op::loop:
      return enter_loop(i);
    case op::either:
    case op::group:
      return me.first;
    case op::branch:
      if (me.next >= 0) {
        wait(me.next);
      }
      return me.first;
    case op::look:
      looks_twice = looks_twice || look != none;
      look = i;
      return me.next;
    default:
      add_way(place_of[i]);
      return arrived;
    }
  }

  constexpr int enter_loop(int i) noexcept {
    const part &me = g.code[i];
    if (me.b == 0) {
      return me.next;
    }
    if (me.has(simple)) {
      return go_round(i, 0);
    }
    return me.a > 0 ? me.first : one_or_other(me, me.first, me.next);
  }
  /// Goes on in a loop over single characters that has taken some of them.
  constexpr int go_round(int i, int rounds) noexcept {
    const part &me = g.code[i];
    const int last = rounds_of(me) - 1;
    const int again =
        g.code_count + place_of[i] + (rounds < last ? rounds : last);
    if (rounds < me.a) {
      return again;
    }
    return rounds == me.b ? me.next : one_or_other(me, again, me.next);
  }

  constexpr int leave(int i) noexcept {
    const part &me = g.code[i];
    switch (me.kind) {
    case op::whole:
      add_way(match_end);
      return arrived;
    case op::loop:
      return me.b == 1 ? me.next : one_or_other(me, me.first, me.next);
    case op::branch:
      return g.code[me.a].next;
    default:
      return me.next;
    }
  }

  // States. The first member of a row is 1 + the terminal that has matched, or
  // 0. The others are places: twice the number, and 1 more if the terminal is
  // here only to be ignored.

  int row = 0;
  int best = none;
  bool best_is_wanted = false;
  int chosen = 0;   ///< the class that the state goes on with,
  class_set same{}; ///< and all that lead to the same state
  int done = none;  ///< a terminal whose other places come too late

  constexpr void begin_row() noexcept {
    ++row;
    best = none;
    done = none;
    states.add(0);
  }

  constexpr void add_place(int to, bool is_wanted) noexcept {
    if (last_row[to] != row) {
      last_row[to] = row;
      states.add(2 * to + (is_wanted ? 0 : 1));
    }
  }

  constexpr void go_on_from(int state) noexcept {
    const int first = states.first[state] + 1;
    const int last = states.first[state + 1];
    if ((state + 1) * width > most_numbers) {
      overflow = true;
      return;
    }
    const std::uint32_t match = match_number(states.members[first - 1] - 1);
    rows[state * width] = match;
    cell_to[state] = first == last ? cell_last | match
                                   : static_cast<std::uint32_t>(state * width);
    class_set left{};
    for (int i = first; i < last; ++i) {
      left.add(places[states.members[i] / 2].takes);
    }
    const int edges_before = edge_count;
    while (!left.is_empty() && !overflow) {
      chosen = left.first();
      same = left;
      begin_row();
      for (int i = first; i < last; ++i) {
        go_behind(states.members[i]);
      }
      const int to = end_row();
      left.remove(same);
      if (to == state) {
        const bool is_all = left.is_empty() && edge_count == edges_before;
        begin_with_run(state, is_all);
      }
      add_edge(state, to);
    }
  }
  constexpr void add_edge(int from, int to) noexcept {
    if (edge_count == most_edges) {
      overflow = true;
      return;
    }
    edges[edge_count++] = {from, to, same};
  }
  /// Writes where a row goes with all classes of an edge.
  constexpr void write_edge(const lex_edge &edge) noexcept {
    std::uint32_t *const row_of = rows + edge.from * width;
    std::uint32_t *const columns = row_of + automaton_view::first_class;
    const std::uint32_t to = cell_to[edge.to];
    for (std::uint64_t bits = edge.with.low; bits != 0; bits &= bits - 1) {
      columns[lowest_bit(bits)] = to;
    }
    for (std::uint64_t bits = edge.with.high; bits != 0; bits &= bits - 1) {
      columns[64 + lowest_bit(bits)] = to;
    }
    if (has_wide(edge.with)) {
      // What comes first of such a character is one byte of it.
      columns[0] = cell_wide;
    }
  }
  constexpr std::uint32_t match_number(int terminal) const noexcept {
    return static_cast<std::uint32_t>(
        terminal == none
            ? 0
            : symbol_of[terminal] * 2 + (g.syms[terminal].ignored ? 1 : 0));
  }

  /// A state that a row leads to again begins with a run. If that is all that
  /// the row does, the match ends with the run.
  constexpr void begin_with_run(int state, bool is_all) noexcept {
    const int run = run_over(same);
    if (run != 0) {
      const bool is_closed = is_all && (!has_wide(same) || has_all_wide(same));
      cell_to[state] = static_cast<std::uint32_t>(state * width) +
                       static_cast<std::uint32_t>(run) * cell_run +
                       (is_closed ? +cell_closed : 0U);
    }
  }

  /// Whether a set has some of the classes beyond ASCII. They are the last
  /// ones.
  constexpr bool has_wide(const class_set &set) const noexcept {
    const int first = classes.wide.first_named;
    return first < 64 ? (set.low >> first | set.high) != 0
                      : set.high >> (first - 64) != 0;
  }
  constexpr bool has_all_wide(const class_set &set) const noexcept {
    bool all = true;
    for (int i = classes.wide.first_named; i < classes.count; ++i) {
      all = all && set.has(i);
    }
    return all;
  }

  /// 1 + the number of the run over some classes, or 0 if the processor can't
  /// do it at once.
  constexpr int run_over(const class_set &over) noexcept {
    int i = 0;
    while (i < run_count && !run_sets[i].is_same(over)) {
      ++i;
    }
    if (i == most_runs) {
      return 0;
    }
    if (i == run_count) {
      run_sets[i] = over;
      runs[run_count++] = make_run(over);
    }
    return runs[i].kind == byte_run::slowly ? 0 : i + 1;
  }
  constexpr byte_run make_run(const class_set &over) const noexcept {
    ascii_set inside{};
    for (int i = 1; i < classes.wide.first_named; ++i) {
      if (over.has(i)) {
        inside.add(classes.ascii[i]);
      }
    }
    return run_of(inside, has_all_wide(over));
  }

  /// Adds what comes behind a place, if it takes the chosen class.
  constexpr void go_behind(int member) noexcept {
    const lex_place &from = places[member / 2];
    if (from.terminal == done || !tells(from.takes)) {
      return;
    }
    if (from.ways < 0) {
      add_place(~from.ways, member % 2 == 0);
      return;
    }
    for (int i = first_way[from.ways];
         i < first_way[from.ways + 1] && done != from.terminal; ++i) {
      if (ways[i].look != none && !tells(fits(ways[i].look))) {
        continue;
      }
      if (ways[i].to == match_end) {
        done = from.terminal;
        end_match(from.terminal, member % 2 == 0);
      } else {
        add_place(ways[i].to, member % 2 == 0);
      }
    }
  }
  /// Whether a set has the chosen class. Those for which the answer is another
  /// one lead to another state.
  constexpr bool tells(const class_set &set) noexcept {
    const bool has = set.has(chosen);
    const std::uint64_t others = has ? 0 : ~std::uint64_t{0};
    same.low &= set.low ^ others;
    same.high &= set.high ^ others;
    return has;
  }
  /// The classes that fit a look at the character before.
  constexpr class_set fits(int i) const noexcept {
    class_set found = places[place_of[g.code[g.code[i].first].next]].takes;
    if (g.code[i].has(negative)) {
      found.invert();
    }
    return found;
  }

  /// A terminal matches here. It may be better than the one before, in the
  /// order of lexer.hpp.
  constexpr void end_match(int terminal, bool is_wanted) noexcept {
    if (best == none || is_better(terminal, is_wanted)) {
      best = terminal;
      best_is_wanted = is_wanted;
    }
  }
  constexpr bool is_better(int terminal, bool is_wanted) const noexcept {
    const csym &one = g.syms[terminal];
    const csym &other = g.syms[best];
    if (one.prio != other.prio) {
      return one.prio > other.prio;
    }
    if (is_wanted != best_is_wanted) {
      return is_wanted;
    }
    if ((one.lit_off >= 0) != (other.lit_off >= 0)) {
      return one.lit_off >= 0;
    }
    return terminal < best;
  }

  /// Ends a row. A match leaves no chance to terminals of lower priority, and
  /// when all terminals are to be ignored, nobody has to know that.
  constexpr int end_row() noexcept {
    const int first = states.first[states.count];
    int kept = first + 1;
    bool all_ignored = best == none || !best_is_wanted;
    for (int i = first + 1; i < states.size; ++i) {
      const int member = states.members[i];
      if (best == none ||
          g.syms[places[member / 2].terminal].prio >= g.syms[best].prio) {
        states.members[kept++] = member;
        all_ignored = all_ignored && member % 2 != 0;
      }
    }
    states.size = kept;
    states.members[first] = best + 1;
    for (int i = first + 1; all_ignored && i < kept; ++i) {
      --states.members[i];
    }
    const int state = states.finish();
    overflow = overflow || states.overflow;
    return state;
  }
};

} // namespace ctparsing::detail
CTPARSING_RUN_ONCE_END

#endif
