#ifndef CTLARK__NODE__HPP
#define CTLARK__NODE__HPP

#ifndef CTLARK_IN_A_MODULE
#include <cstdint>
#endif

// The parts of a grammar as the reader (reader.hpp) leaves them for
// compile.hpp: a tree of nodes in one array, linked by index.

namespace ctlark::detail {

enum class pk : std::uint8_t {
  seq,    // children in order
  alt,    // children are alternatives
  star,   // one child, zero or more
  plus,   // one child, one or more
  opt,    // one child, zero or one
  rep,    // one child, a = min, b = max (-1 = unbounded)
  chr,    // a = the character
  range,  // a = low, b = high
  any,    // any character (except newline, unless dotall)
  str,    // literal string: a = pool offset, b = length
  cls,    // character class, a = 1 if negated, children are members
  cw,     // \w   word character
  cd,     // \d   digit
  cs,     // \s   whitespace
  cnw,    // \W
  cnd,    // \D
  cns,    // \S
  rref,   // rule reference, a = symbol id
  tref,   // terminal reference, a = symbol id
  ci,     // one child, match case-insensitively
  dotall, // one child, any also matches newline
  rx,     // one child, came from a /regex/: ONE terminal in a rule body
  plook,  // one child, positive lookahead (?=...): zero-width
  nlook   // one child, negative lookahead (?!...): zero-width
};

struct cnode {
  pk kind;
  int a;
  int b;
  int child;
  int sib;
};

} // namespace ctlark::detail

#endif
