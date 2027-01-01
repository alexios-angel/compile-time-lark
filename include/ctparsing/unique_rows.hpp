#ifndef CTPARSING__UNIQUE_ROWS__HPP
#define CTPARSING__UNIQUE_ROWS__HPP

#include "run_once.hpp"

// Rows of numbers, each of which is there only once. The states of the parser
// and of the lexer are made with it: a state is all that can go on after the
// same symbols, and two with the same row are the same state.

CTPARSING_RUN_ONCE_BEGIN
namespace ctparsing::detail {

/// The memory of the rows, which belongs to somebody else.
struct rows_room {
  int *first; ///< where each row begins, and one more
  int *older; ///< the row before in the same bucket
  int *members;
  int most_rows; ///< less than `first` and `older` have
  int most_members;
};

struct unique_rows : rows_room {
  int count = 0;
  int size = 0; ///< of the members, with those of the row that is being made
  bool overflow = false;

  explicit constexpr unique_rows(const rows_room &room) noexcept
      : rows_room{room} {}

  constexpr void add(int member) noexcept {
    if (size == most_members) {
      overflow = true;
      return;
    }
    members[size++] = member;
  }
  /// Adds a member behind all smaller ones of its row.
  constexpr void add_in_order(int member) noexcept {
    add(member);
    for (int at = size - 1;
         !overflow && at > first[count] && members[at - 1] > member; --at) {
      members[at] = members[at - 1];
      members[at - 1] = member;
    }
  }

  /// Ends the row that is being made. Gives its number, or that of an older one
  /// with the same members.
  constexpr int finish() noexcept {
    unsigned hash = 0;
    for (int i = first[count]; i < size; ++i) {
      hash = hash * 31 + static_cast<unsigned>(members[i]);
    }
    int &newest = bucket[hash % buckets];
    for (int row = newest; row != 0; row = older[row - 1]) {
      if (is_new_one(row - 1)) {
        size = first[count];
        return row - 1;
      }
    }
    if (count == most_rows) {
      overflow = true;
      return 0;
    }
    older[count] = newest;
    newest = ++count;
    first[count] = size;
    return count - 1;
  }

private:
  static constexpr unsigned buckets = 256;
  int bucket[buckets]{}; ///< 1 + the newest row in each

  constexpr bool is_new_one(int row) const noexcept {
    const int *const one = members + first[row];
    const int *const other = members + first[count];
    const int length = size - first[count];
    if (first[row + 1] - first[row] != length) {
      return false;
    }
    int i = 0;
    while (i < length && one[i] == other[i]) {
      ++i;
    }
    return i == length;
  }
};

} // namespace ctparsing::detail
CTPARSING_RUN_ONCE_END

#endif
