#ifndef CTPARSING__AUTOMATON__HPP
#define CTPARSING__AUTOMATON__HPP

#include "byte_run.hpp"
#include "char_classes.hpp"
#include "lr_rules.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#endif

// The tables of the fast parser (shift_reduce.hpp), which automaton_maker.hpp
// makes. This parser never looks at more than one token to know how to go on.
// Where a grammar needs more, it gives up, and leaves the text to another one.
//
// Both the lexer and the parser go from state to state. A state is a row in a
// table, and its number is where the row begins there.

namespace ctparsing::detail {

/// What a production leaves in the tree.
enum class leaves : std::uint8_t {
  children, ///< what its symbols leave
  one,      ///< the same if that is one node, or else a tree
  tree
};

/// A production whose symbols have all been read.
struct reduction {
  std::int16_t length;
  std::int16_t rule;       ///< the symbol that takes their place
  std::int16_t production; ///< of the grammar
  std::uint8_t gap_count;
  leaves what;
};

/// What the parser does with a symbol.
struct parser_cell {
  /// 0 if the symbol can't come here, or if nobody knows yet what to do with
  /// it. Negative for ~a reduction that has to come first. Otherwise twice the
  /// next row, and 1 more if the tree needs the token.
  int to;
  /// What comes after that: a row of the lexer, which finds the next token, or
  /// ~a reduction that needs none. This is times 2^wrap_bits. Below that is a
  /// reduction that makes a tree of the token alone, or 0.
  int then;
};
inline constexpr int wrap_bits = 12;
inline constexpr int wrap_mask = (1 << wrap_bits) - 1;

/// What the lexer does with a class of characters. Below 2^24, it is the next
/// row, or 0 for no match. Besides, there are these:
enum lexer_cell : std::uint32_t {
  cell_wide = 1, ///< the character is beyond ASCII, so somebody has to read it
  cell_row = 0xFFFFFF,
  cell_run = 0x1000000,     ///< times 1 + the number of a run that begins there
  cell_runs = 0x3F000000,   ///< all bits of that number
  cell_closed = 0x40000000, ///< the match ends with the run
  cell_last = 0x80000000    ///< the match ends here. What matches is in the
                            ///< place of the row.
};

struct automaton_view {
  // A row of the lexer begins with what has matched there: twice the symbol of
  // a terminal, or 0 if the parser doesn't know it, and 1 more if it is to be
  // ignored. After that there is a column for each class of characters.
  static constexpr int first_class = 1;
  const std::uint32_t *lexer;
  int lexer_width;
  int first_row; ///< where every token begins, or none if that depends on the
                 ///< state of the parser
  const unsigned char *column_of; ///< for each byte
  const byte_run *runs;
  const wide_classes *wide;

  // A row of the parser has a column for each symbol. The first one says with
  // which row the lexer begins.
  const parser_cell *parser;
  int parser_width;
  int end_of_text;             ///< its symbol
  const reduction *reductions; ///< the first one is the end
  const int *first_gap;        ///< of each reduction
  const lr_gap *gaps;
  const int *terminals; ///< the number of each symbol in the grammar
};

} // namespace ctparsing::detail

#endif
