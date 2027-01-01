#ifndef CTPARSING_TESTS_VALUES_HPP
#define CTPARSING_TESTS_VALUES_HPP

#include <ctparsing.hpp>

#include <string>
#include <string_view>

/// A text that is a template argument, as the parser gets it when it runs.
template <CTPARSING_STRING_INPUT text> struct text_of {
#if CTLL_CNTTP_COMPILER_CHECK
  static constexpr auto here = text;
#else
  static constexpr auto &here = text;
#endif
  static constexpr std::string_view view =
      ctparsing::detail::bytes_of<here>::view;
};

/// Writes where each node is in the text, a tree before its children: its bytes
/// from 0, and its lines and columns from 1. A tree without a text has a `-`.
struct places_format {
  template <typename Sink>
  constexpr void operator()(Sink &out,
                            const ctparsing::detail::place &root) const {
    using order = ctparsing::detail::parents_first;
    for (int id = order::first(root); id != ctparsing::detail::none;
         id = order::next(root, id)) {
      const ctparsing::node at{root.rooted(id)};
      out.put(id == root.id ? "" : " ");
      if (at.start_pos() == at.end_pos()) {
        out.put("-");
        continue;
      }
      put(out, "", at.start_pos());
      put(out, "-", at.end_pos());
      put(out, "@", at.line());
      put(out, ":", at.column());
      put(out, "-", at.end_line());
      put(out, ":", at.end_column());
    }
  }

private:
  template <typename Sink>
  static constexpr void put(Sink &out, std::string_view before,
                            std::size_t number) {
    out.put(before);
    ctparsing::detail::put_number(out, static_cast<std::int64_t>(number));
  }
};

constexpr auto places(ctparsing::node tree) {
  return ctparsing::printed<ctparsing::detail::place, places_format>{
      tree.where(), {}};
}

/// Whether the parser makes the same tree once more when it runs.
template <typename Parser>
bool is_same_later(std::string_view text, ctparsing::node tree) {
  const ctparsing::parse_tree later = Parser::parse(text);
  return later == tree && std::string(later.repr()) == tree.repr() &&
         std::string(places(later)) == places(tree);
}

/// Whether the value that lark<grammar>::parse<text>() gives is the same tree
/// as the type that ctparsing::parse<grammar, text>() gives.
template <CTPARSING_STRING_INPUT grammar, CTPARSING_STRING_INPUT text,
          CTPARSING_STRING_INPUT start = ctparsing::default_start_rule>
constexpr bool is_same_as_type() {
  using parser = ctparsing::lark<grammar, start>;
  const auto type = ctparsing::parse<grammar, text, start>();
  const ctparsing::node value = parser::template parse<text>();
  if (!ctparsing::detail::is_constant_evaluated() &&
      !is_same_later<parser>(text_of<text>::view, value)) {
    return false;
  }
  if constexpr (type.is_tree()) {
    return value.repr() == type.repr() && value.pretty() == type.pretty();
  } else if constexpr (type.is_token()) {
    return value.repr() == type.repr() && value == type.value();
  } else {
    return value.repr() == type.repr() && value.is_none();
  }
}

/// Whether a text is refused, while compiling and when this runs.
template <CTPARSING_STRING_INPUT grammar, CTPARSING_STRING_INPUT text,
          CTPARSING_STRING_INPUT start = ctparsing::default_start_rule>
constexpr bool is_refused() {
  if (!ctparsing::detail::is_constant_evaluated() &&
      ctparsing::lark<grammar, start>::try_parse(text_of<text>::view)) {
    return false;
  }
  return !ctparsing::is_valid<grammar, text, start>;
}

#endif
