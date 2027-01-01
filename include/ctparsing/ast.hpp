#ifndef CTPARSING__AST__HPP
#define CTPARSING__AST__HPP

#include "program.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstdint>
#endif

// The parts of a grammar as the readers (reader.hpp, regex_reader.hpp) leave
// them for compile.hpp: a tree of nodes in one array, linked by their numbers.

namespace ctparsing::detail {

enum class pk : std::uint8_t {
  // In rules and terminals. A regex has the first ones, too.
  seq,   // children in order
  rep,   // one child, a to b times. The flags are lazy and possessive, or
         // leaves_none
  range, // the characters from a to b
  alt,   // children are alternatives
  str,   // a text: b bytes from a on in the pool. The flag is folds
  rx,    // regex number a. The child is what it matches
  rref,  // rule a
  tref,  // terminal a. The flag says what becomes of its token
  use,   // the rule that template a, or parameter b, makes of the children
  param, // what the rule gets for its parameter number a

  // In regexes only.
  either, // children are alternatives, of which the first ones count first
  chr,    // character a
  dot,    // any character
  set,    // one of the children, or, with the flag negative, none of them
  cls,    // a character of class a, or, with the flag negative, another one
  mode,   // one child, for which the modes a are on and the modes b are off
  group,  // one child, which is group a
  atomic, // one child, only in the first way that matches
  look,   // one child, which is here. The flags are negative and behind
  test,   // the first child if group a is set, or else the second one
  again,  // what group a has matched
  place,  // op number a, which asks about the place. The flag is negative
};

/// The flag of [x], for which lark leaves a None in the tree if x isn't there.
/// In a terminal it means nothing.
inline constexpr int leaves_none = 128;

/// Whether the token of a terminal stays in the tree: a text in a rule goes, a
/// regex stays, and for a name its first character decides.
enum token_fate : std::uint8_t { by_name, dropped, kept };

struct cnode {
  pk kind;
  std::uint8_t flags;
  int a;
  int b;
  int child;
  int sib;
};

/// What is known about a regex besides its nodes.
struct regex_text {
  int from; ///< where its text is in the pool
  int size;
  int flags; ///< the letters behind it, as modes
  int groups;
  bool asks;  ///< whether a part of it asks what a group has matched
  int length; ///< of lark's own wording if that is another one, or else 0
};

/// The mode that a letter stands for, or none.
constexpr int flag_of(char letter) noexcept {
  switch (letter) {
  case 'i':
    return folds;
  case 'm':
    return lines;
  case 's':
    return dot_all;
  case 'a':
    return only_ascii;
  case 'x':
    return verbose;
  case 'u':
    return unicode;
  default:
    return none;
  }
}

} // namespace ctparsing::detail

#endif
