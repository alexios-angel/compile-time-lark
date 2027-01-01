#ifndef CTPARSING__CHART__HPP
#define CTPARSING__CHART__HPP

#include "grammar.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#endif

// The chart of the Earley parser: every way in which the rules can have read
// the tokens so far.
//
// An item is a production that has been read up to one of its symbols. It
// begins when another item waits for its left side, and remembers that one, its
// asker, in place of the position where it began. So a finished item finds
// those that go on without a search. Items also remember what they have read,
// and that is the parsed tree.
//
// The items of one set have read the same number of tokens. A set is complete
// before the next token is read.

namespace ctparsing::detail {

/// The memory of a chart. In all of these arrays, 0 stands for "none", which
/// they have to be full of at first.
struct chart_room {
  std::size_t items; // the size of each array up to `seen`
  int *at;           // the next symbol, as an index into g.rhs_pool
  int *asker;        // the first item that waited for the left side
  int *set;          // how many tokens have been read
  int *prev;         // the item before the last symbol was read
  int *child;        // the finished item that was read, none for a token
  // The next item that waits for the same symbol in the same set. For the first
  // finished item that answers an asker in a set: the best one that does.
  int *link;
  int *done;  // for an asker: the newest finished item that answers it
  int *older; // the item before in the same bucket
  int *seen;  // the last walk of leads_to() that came here
  // For each symbol of the grammar:
  int *newest; // 1 + the newest asker
  int *wanted; // the terminals that this set waits for
};

struct chart : chart_room {
  const grammar_view &g;

  int count = 1; // Item 0 isn't a production. It waits for the start rule.
  int set_now = 0;
  int set_begin = 1; // the first item of this set
  int wanted_count = 0;
  static constexpr int buckets = 256;
  int bucket[buckets]{};
  int walks = 0;
  bool overflow = false;

  constexpr chart(const grammar_view &tables, const chart_room &room) noexcept
      : chart_room{room}, g{tables} {}

  constexpr void begin(int start) noexcept {
    newest[start] = 1;
    predict(start, 0);
    complete_set();
  }

  /// Reads a token that this set waits for, and completes the next set.
  constexpr void read(int terminal) noexcept {
    int waiting = newest[terminal] - 1;
    ++set_now;
    set_begin = count;
    wanted_count = 0;
    for (; waiting != 0; waiting = link[waiting]) {
      add(at[waiting] + 1, asker[waiting], waiting, 0);
    }
    complete_set();
  }

  constexpr bool is_wanted(int terminal) const noexcept {
    return newest[terminal] != 0 && set[newest[terminal] - 1] == set_now;
  }

  /// Whether the start rule can have read all tokens so far. Its best way to do
  /// so is link[done[0]].
  constexpr bool accepts() const noexcept {
    return done[0] != 0 && set[done[0]] == set_now;
  }

private:
  /// Goes on with each item of this set, also with those that this adds.
  constexpr void complete_set() noexcept {
    for (int item = set_begin; item < count && !overflow; ++item) {
      const int symbol = g.rhs_pool[at[item]];
      if (symbol < 0) {
        finish(item);
      } else {
        wait(item, symbol);
      }
    }
  }

  constexpr int add(int where, int asked_by, int before, int what) noexcept {
    if (count == static_cast<int>(items)) {
      overflow = true;
      return 0;
    }
    at[count] = where;
    asker[count] = asked_by;
    set[count] = set_now;
    prev[count] = before;
    child[count] = what;
    return count++;
  }

  constexpr void predict(int rule, int asked_by) noexcept {
    for (int p = g.syms[rule].first_prod; p != 0; p = g.prods[p - 1].next) {
      add(g.prods[p - 1].rhs_off, asked_by, 0, 0);
    }
  }

  constexpr void wait(int item, int symbol) noexcept {
    const int first = newest[symbol] - 1;
    if (first >= 0 && set[first] == set_now) {
      link[item] = link[first];
      link[first] = item;
      if (done[first] != 0) { // the symbol can be empty
        advance(item, done[first]);
      }
      return;
    }
    newest[symbol] = item + 1;
    if (g.syms[symbol].terminal) {
      wanted[wanted_count++] = symbol;
    } else {
      predict(symbol, item);
    }
  }

  constexpr void finish(int item) noexcept {
    const int first = done[asker[item]];
    if (first != 0 && set[first] == set_now) {
      // The same symbol with another production. The one that is listed first
      // in the grammar counts.
      if (at[item] < at[link[first]] && !leads_back(item, first)) {
        link[first] = item;
      }
      return;
    }
    done[asker[item]] = item;
    link[item] = item;
    int waiting = asker[item];
    do {
      advance(waiting, item);
      waiting = link[waiting];
    } while (waiting != 0);
  }

  static constexpr int bucket_of(int where, int asked_by) noexcept {
    return static_cast<int>(
        ((static_cast<unsigned>(asked_by) * 0x9E3779B1U) >> 24) ^
        (static_cast<unsigned>(where) & 255U));
  }

  /// Adds the item after `waiting`, for which what it waits for has been read.
  constexpr void advance(int waiting, int what) noexcept {
    if (waiting == 0) {
      return;
    }
    const int where = at[waiting] + 1;
    const int asked_by = asker[waiting];
    int &newest_in_bucket = bucket[bucket_of(where, asked_by)];
    for (int old = newest_in_bucket; old != 0 && set[old] == set_now;
         old = older[old]) {
      if (at[old] == where && asker[old] == asked_by) {
        improve(old, waiting, what);
        return;
      }
    }
    const int item = add(where, asked_by, waiting, what);
    older[item] = newest_in_bucket;
    newest_in_bucket = item;
  }

  /// The same symbols can be read in another way. Takes it if the first symbol
  /// that differs is longer there.
  constexpr void improve(int item, int before, int what) noexcept {
    bool longer = false;
    for (int a = before, b = prev[item]; a != b; a = prev[a], b = prev[b]) {
      longer = set[a] > set[b];
    }
    if (!longer || leads_back(item, before, what)) {
      return;
    }
    prev[item] = before;
    child[item] = what;
    // Those that go on after an empty symbol have to compare again.
    const int symbol = g.rhs_pool[at[item]];
    if (symbol >= 0 && newest[symbol] != 0) {
      const int first = newest[symbol] - 1;
      if (set[first] == set_now && done[first] != 0) {
        advance(item, done[first]);
      }
    }
  }

  // Rules such as `a: a | "x"` can read the same text as a part of itself. A
  // tree can't, so a new link must not lead back to where it begins.

  constexpr bool leads_back(int item, int finished) noexcept {
    ++walks;
    return leads_to(item, 0, finished);
  }

  constexpr bool leads_back(int item, int before, int what) noexcept {
    ++walks;
    return (set[before] == set_now && leads_to(before, item, 0)) ||
           (what != 0 && set[before] == set[asker[item]] &&
            leads_to(link[what], item, 0));
  }

  /// Whether what `item` has read has the item `goal` in it, or `finished_goal`
  /// as a child. Only children that read just as much can.
  constexpr bool leads_to(int item, int goal, int finished_goal) noexcept {
    const int origin = set[asker[item]];
    for (int part = item; part != goal; part = prev[part]) {
      const int before = prev[part];
      if (before == 0) {
        return false;
      }
      if (set[before] == origin &&
          child_leads_to(child[part], goal, finished_goal)) {
        return true;
      }
      if (set[before] != set_now) {
        return false;
      }
    }
    return true;
  }

  constexpr bool child_leads_to(int what, int goal,
                                int finished_goal) noexcept {
    if (what == 0 || seen[what] == walks) {
      return false;
    }
    seen[what] = walks;
    return what == finished_goal || leads_to(link[what], goal, finished_goal);
  }
};

} // namespace ctparsing::detail

#endif
