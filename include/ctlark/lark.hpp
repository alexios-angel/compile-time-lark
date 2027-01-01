#ifndef CTLARK__LARK__HPP
#define CTLARK__LARK__HPP

#include "../ctlark.hpp"
#include "node.hpp"
#ifndef CTLARK_IN_A_MODULE
#include <string_view>
#endif

// The parser as an object, with the names that things have in Python's lark:
//
//   constexpr ctlark::lark<grammar> parser;
//   constexpr auto tree = parser.parse<"1 + 2">();
//   static_assert(tree.data() == "add");

namespace ctlark {

/// A parser for a grammar. It reads texts from its start rule, unless it is
/// told of another one.
CTLL_EXPORT template <CTLARK_STRING_INPUT grammar,
                      CTLARK_STRING_INPUT start = default_start_rule>
class lark {
public:
  static constexpr bool valid = grammar_valid<grammar>;
  static constexpr std::string_view error() noexcept {
    return grammar_error<grammar>();
  }

  constexpr lark() noexcept {
    static_assert(valid, "ctlark: this grammar can't be used. Print "
                         "ctlark::grammar_error<grammar>() for the reason");
  }

  /// Whether a text can be parsed.
  template <CTLARK_STRING_INPUT text, CTLARK_STRING_INPUT from = start>
  static constexpr bool matches = is_valid<grammar, text, from>;

  /// The tree of a text. The compiler makes it once, and it is there for as
  /// long as the program runs.
  template <CTLARK_STRING_INPUT text, CTLARK_STRING_INPUT from = start>
  static constexpr node parse() noexcept {
    using made = detail::parse_def<grammar, text, from>;
    detail::has_to_parse<grammar, text, from>();
    return node{detail::place{&made::def::view,
                              detail::bytes_of<made::in>::view.data(),
                              made::result.nodes, made::result.root()}};
  }
};

} // namespace ctlark

#endif
