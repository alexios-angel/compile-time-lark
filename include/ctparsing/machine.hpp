#ifndef CTPARSING__MACHINE__HPP
#define CTPARSING__MACHINE__HPP

#include "grammar.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstdint>
#include <string_view>
#endif

// Matches a terminal by walking through the parts of its program (program.hpp).
//
// Nothing here calls itself. When there is more than one way to go on, the
// others are put on a stack, and so are the old values of all registers that
// change. A failure then goes back to the newest other way and finds
// everything as it was.

namespace ctparsing::detail {

/// The memory of a machine.
struct machine_room {
  // The registers: a number and a place for each part, and for each group,
  // where it ends and begins.
  int *number;
  int *place;
  // Three numbers for each entry: a register with its old number and place, or
  // ~a part that has another way.
  int *stack;
  std::size_t slots;
  /// A bit for each loop at each place.
  std::uint64_t *dead;
  std::size_t words;
};

/// How many registers a machine needs for the programs of a grammar.
constexpr std::size_t registers_for(const grammar_view &g) noexcept {
  return static_cast<std::size_t>(g.code_count + most_groups) + 1;
}

struct machine : private machine_room {
  const grammar_view &g;
  std::string_view text;
  int end = static_cast<int>(text.size());
  bool overflow = false; ///< the stack was too small
  /// How often a match may go back before it is worth the time to remember from
  /// where that happens.
  int patience = 1000;

  constexpr machine(const grammar_view &tables, std::string_view of,
                    const machine_room &room) noexcept
      : machine_room{room}, g{tables}, text{of} {}

  /// Matches a terminal at a place. Gives where the match ends, or none.
  constexpr int match(int terminal, int start) noexcept {
    root = terminal;
    here = start;
    began = start;
    size = 0;
    tries = 0;
    remembers = false;
    dead_count = 0;
    for (int i = 1; i <= g.code[root].a; ++i) {
      number[group(i)] = none;
    }
    int where = g.code[root].first;
    while (where != failed && where != ~root && !overflow) {
      where = where >= 0 ? enter(where) : leave(~where);
      if (where == failed) {
        where = go_back();
      }
    }
    return where == ~root && !overflow ? here : none;
  }

private:
  /// Goes back instead of going on.
  static constexpr int failed = 0x7FFFFFFF;
  /// Stands for the rounds of a loop that has tried everything from a place.
  static constexpr int no_way_left = -1;

  int root = 0;
  int here = 0;
  int began = 0;

  std::size_t size = 0; ///< of the stack

  constexpr int group(int which) const noexcept { return g.code_count + which; }

  constexpr void push(int what, int n, int at) noexcept {
    if (size + 3 > slots) {
      overflow = true;
      return;
    }
    stack[size] = what;
    stack[size + 1] = n;
    stack[size + 2] = at;
    size += 3;
  }

  /// Gives a register new values and keeps the old ones for the way back.
  constexpr void note(int what, int n, int at) noexcept {
    if (size == 0 || stack[size - 3] != what) {
      push(what, number[what], place[what]);
    }
    number[what] = n;
    place[what] = at;
  }

  /// Remembers that a part has another way to go on from here.
  constexpr void remember(int i, int n) noexcept { push(~i, n, here); }

  /// Goes back to the newest other way that doesn't fail at once.
  constexpr int go_back() noexcept {
    int where = failed;
    while (where == failed && size > 0) {
      size -= 3;
      const int what = stack[size];
      const int n = stack[size + 1];
      if (what >= 0) {
        number[what] = n;
        place[what] = stack[size + 2];
      } else {
        count_try();
        here = stack[size + 2];
        where = retry(~what, n);
      }
    }
    return where;
  }

  /// Forgets the other ways above a height, but not the old values.
  constexpr void forget_ways(std::size_t height) noexcept {
    std::size_t kept = height;
    for (std::size_t i = height; i < size; i += 3) {
      if (stack[i] >= 0) {
        stack[kept] = stack[i];
        stack[kept + 1] = stack[i + 1];
        stack[kept + 2] = stack[i + 2];
        kept += 3;
      }
    }
    size = kept;
  }

  /// Gives all registers the values that they had at a height.
  constexpr void undo(std::size_t height) noexcept {
    while (size > height) {
      size -= 3;
      const int what = stack[size];
      if (what >= 0) {
        number[what] = stack[size + 1];
        place[what] = stack[size + 2];
      }
    }
  }

  // Going through the program. These functions give the part to enter next,
  // ~the part whose end is reached, or failed.

  constexpr int enter(int i) noexcept {
    const part &me = g.code[i];
    switch (me.kind) {
    case op::text:
      return take_text(me) ? me.next : failed;
    case op::one_of:
      return take_one(me) ? me.next : failed;
    case op::loop:
      return is_quick(me) ? run_through(i) : begin_round(i, 0);
    case op::either:
      return enter_branch(me.first);
    case op::group:
      note(i, 0, here);
      return me.first;
    case op::atomic:
    case op::look:
      return enter_once(i);
    case op::test:
      return number[group(me.a)] != none ? g.code[me.first].first
                                         : enter_second(me);
    case op::again:
      return take_again(me) ? me.next : failed;
    case op::back:
      return go_behind(me.a) ? me.next : failed;
    default:
      return holds(me) ? me.next : failed;
    }
  }

  /// Enters a branch of an either. The next one is the other way.
  constexpr int enter_branch(int i) noexcept {
    const part &me = g.code[i];
    if (me.next >= 0) {
      remember(i, 0);
    }
    return me.first;
  }

  /// A test without a second branch has nothing to do then.
  constexpr int enter_second(const part &me) const noexcept {
    const int second = g.code[me.first].next;
    return second >= 0 ? g.code[second].first : me.next;
  }

  constexpr int leave(int i) noexcept {
    const part &me = g.code[i];
    switch (me.kind) {
    case op::loop:
      return end_round(i);
    case op::branch:
      return g.code[me.a].next;
    case op::group:
      note(group(me.a), here, place[i]);
      return me.next;
    case op::atomic:
      forget_ways(static_cast<std::size_t>(number[i]));
      return me.next;
    case op::look:
      return leave_look(i);
    default:
      return me.next;
    }
  }

  /// Takes the other way that a part has remembered.
  constexpr int retry(int i, int n) noexcept {
    const part &me = g.code[i];
    switch (me.kind) {
    case op::loop:
      return retry_loop(i, n);
    case op::branch:
      return enter_branch(me.next);
    default: // a look at what must not be here
      return me.next;
    }
  }

  // Loops

  /// Whether a loop can go through all of its characters at once. A lazy one
  /// goes round by round when it has to remember from where it fails.
  constexpr bool is_quick(const part &me) const noexcept {
    return me.has(simple) && (!me.has(lazy) || !remembers || me.b >= 0);
  }

  /// Begins another round, or goes on behind the loop.
  constexpr int begin_round(int i, int rounds) noexcept {
    const part &me = g.code[i];
    if (rounds >= me.a) {
      if (rounds == me.b) {
        return me.next;
      }
      if (me.b < 0 && remembers && !may_go_on(i)) {
        return failed;
      }
      remember(i, rounds);
      if (me.has(lazy)) {
        return me.next;
      }
    }
    note(i, rounds, here);
    return me.first;
  }

  /// A round that takes nothing is the last one, unless the loop needed it.
  /// Without that, a loop without a limit would never end.
  constexpr int end_round(int i) noexcept {
    const part &me = g.code[i];
    const int rounds = number[i] + 1;
    return here == place[i] && rounds > me.a ? me.next : begin_round(i, rounds);
  }

  /// Goes through the characters of a quick loop, up to a place from which
  /// everything has failed before.
  constexpr int run_through(int i) noexcept {
    const part &me = g.code[i];
    const part &one = g.code[me.first];
    const bool gives_back = !me.has(lazy) && !me.has(possessive);
    const bool asks = gives_back && me.b < 0 && remembers && is_kept(i);
    const int most = me.has(lazy) ? me.a : me.b;
    int count = 0;
    while (count != most && !(asks && is_dead_end(i)) && take_one(one)) {
      ++count;
    }
    if (count < me.a) {
      return failed;
    }
    if (me.has(lazy) ? count != me.b : gives_back && count > me.a) {
      remember(i, count);
    }
    return asks && !may_go_on(i) ? failed : me.next;
  }

  constexpr int retry_loop(int i, int n) noexcept {
    const part &me = g.code[i];
    if (n == no_way_left) {
      give_up(i);
      return failed;
    }
    if (!is_quick(me)) {
      if (me.has(lazy)) {
        note(i, n, here);
      }
      return me.has(lazy) ? me.first : me.next;
    }
    if (!me.has(lazy)) {
      here = step_back(text, here);
      --n;
    } else if (take_one(g.code[me.first])) {
      ++n;
    } else {
      return failed;
    }
    if (n != (me.has(lazy) ? me.b : me.a)) {
      remember(i, n);
    }
    return !remembers || may_go_on(i) ? me.next : failed;
  }

  // Failures. The machine remembers from which places a loop can't come to a
  // match. Without that, (a+)*b would need twice as long to fail for every a
  // more, because there are so many ways to share the letters out between the
  // loops.

  std::size_t dead_count = 0; ///< how many words of `dead` are in use
  int tries = 0;
  bool remembers = false;

  /// The match goes back. If a part asks for a group, no failure is sure to
  /// happen again, and nothing can be remembered.
  constexpr void count_try() noexcept {
    if (++tries == patience && g.code[root].a == 0) {
      remembers = true;
    }
  }

  constexpr int part_around(int i) const noexcept {
    while (g.code[i].next >= 0) {
      i = g.code[i].next;
    }
    return ~g.code[i].next;
  }

  /// Whether to remember where a loop without a limit fails. That it does has
  /// to depend on the place alone, and not on how many rounds are left of a
  /// loop around it.
  constexpr bool is_kept(int loop) const noexcept {
    bool all = g.code[loop].b < 0;
    for (int i = part_around(loop); all && i != root; i = part_around(i)) {
      all = g.code[i].kind != op::loop || g.code[i].b <= 1;
    }
    return all;
  }

  /// Whether a loop may come to a match from here, with more rounds or without.
  /// If there turns out to be no match, that will be remembered.
  constexpr bool may_go_on(int i) noexcept {
    const bool kept = is_kept(i);
    if (kept && is_dead_end(i)) {
      return false;
    }
    if (kept) {
      remember(i, no_way_left);
    }
    return true;
  }

  /// Everything has been tried from here. Another time there can be more ways
  /// to go on when a loop around this one has taken nothing yet in its round,
  /// or needs more rounds.
  constexpr void give_up(int i) noexcept {
    for (int k = part_around(i); k != root; k = part_around(k)) {
      const part &me = g.code[k];
      if (me.kind == op::loop && (place[k] == here || number[k] + 1 < me.a)) {
        return;
      }
    }
    const std::size_t bit = bit_of(i);
    if (bit / 64 < words) {
      while (dead_count <= bit / 64) {
        dead[dead_count++] = 0;
      }
      dead[bit / 64] |= std::uint64_t{1} << (bit % 64);
    }
  }

  constexpr bool is_dead_end(int i) const noexcept {
    const std::size_t bit = bit_of(i);
    return bit / 64 < dead_count && (dead[bit / 64] >> (bit % 64) & 1U) != 0;
  }

  /// The bit for a loop without a limit at this place.
  constexpr std::size_t bit_of(int i) const noexcept {
    return static_cast<std::size_t>(here - began) *
               static_cast<std::size_t>(g.code[root].b) +
           static_cast<std::size_t>(~g.code[i].b);
  }

  // Looks

  /// Enters a part that keeps only the first way through it.
  constexpr int enter_once(int i) noexcept {
    const part &me = g.code[i];
    note(i, 0, here);
    number[i] = static_cast<int>(size);
    if (me.kind == op::look && me.has(negative)) {
      remember(i, 0);
    }
    return me.first;
  }

  constexpr int leave_look(int i) noexcept {
    const part &me = g.code[i];
    const auto height = static_cast<std::size_t>(number[i]);
    here = place[i];
    if (me.has(negative)) {
      undo(height);
      return failed;
    }
    forget_ways(height);
    return me.next;
  }

  constexpr bool go_behind(int count) noexcept {
    for (; count > 0 && here > 0; --count) {
      here = step_back(text, here);
    }
    return count == 0;
  }

  // What takes characters

  constexpr bool take_one(const part &me) noexcept {
    if (here == end) {
      return false;
    }
    const int byte = byte_at(text, here);
    if (byte < 0x80) {
      here += g.set_ascii[me.a].has(byte) ? 1 : 0;
      return g.set_ascii[me.a].has(byte);
    }
    const character next = read_character(text, here);
    if (!g.has(me.a, next.code, me.has(folds))) {
      return false;
    }
    here += next.size;
    return true;
  }

  constexpr bool take_text(const part &me) noexcept {
    return take(std::string_view{g.pool + me.a, static_cast<std::size_t>(me.b)},
                me);
  }

  constexpr bool take_again(const part &me) noexcept {
    const int last = number[group(me.a)];
    const int first = place[group(me.a)];
    return last != none &&
           take(text.substr(static_cast<std::size_t>(first),
                            static_cast<std::size_t>(last - first)),
                me);
  }

  /// Goes behind a text, if that is here.
  constexpr bool take(std::string_view wanted, const part &me) noexcept {
    const auto length = static_cast<int>(wanted.size());
    if (!me.has(folds)) {
      const bool found = is_at(text, here, wanted);
      here += found ? length : 0;
      return found;
    }
    for (int i = 0; i < length;) {
      if (here == end) {
        return false;
      }
      const character one = read_character(wanted, i);
      const character next = read_character(text, here);
      if (one.code != next.code && !is_same(me, one.code, next.code)) {
        return false;
      }
      i += one.size;
      here += next.size;
    }
    return true;
  }

  /// Whether two characters are the same letter for a part. Python is stricter
  /// about what a group has taken: there, a long s isn't the same as an s.
  static constexpr bool is_same(const part &me, int one, int other) noexcept {
    if (me.has(only_ascii) && (one >= 0x80 || other >= 0x80)) {
      return false;
    }
    return me.kind == op::again ? lower_case(one) == lower_case(other)
                                : is_same_letter(one, other);
  }

  // What asks about the place

  constexpr bool holds(const part &me) const noexcept {
    switch (me.kind) {
    case op::text_begin:
      return here == 0;
    case op::text_end:
      return here == end;
    case op::line_begin:
      return here == 0 || (me.has(lines) && byte_at(text, here - 1) == '\n');
    case op::line_end:
      return here == end || (byte_at(text, here) == '\n' &&
                             (me.has(lines) || here + 1 == end));
    default:
      return is_word_edge(me);
    }
  }

  constexpr bool is_word_edge(const part &me) const noexcept {
    const bool before =
        here > 0 && is_word(step_back(text, here), me.has(only_ascii));
    const bool after = here < end && is_word(here, me.has(only_ascii));
    return (before != after) != me.has(negative);
  }

  constexpr bool is_word(int at, bool ascii) const noexcept {
    return is_in_class(word, read_character(text, at).code, ascii);
  }
};

} // namespace ctparsing::detail

#endif
