#ifndef CTLARK_TESTS_VALUES_HPP
#define CTLARK_TESTS_VALUES_HPP

#include <ctlark.hpp>

/// Writes where each node is in the text, a tree before its children: its bytes
/// from 0, and its lines and columns from 1. A tree without a text has a `-`.
struct places_format {
  template <typename Sink>
  constexpr void operator()(Sink &out,
                            const ctlark::detail::place &root) const {
    using order = ctlark::detail::parents_first;
    for (int id = order::first(root); id != ctlark::detail::none;
         id = order::next(root, id)) {
      const ctlark::node at{root.rooted(id)};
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
    ctlark::detail::put_number(out, static_cast<std::int64_t>(number));
  }
};

constexpr auto places(ctlark::node tree) {
  return ctlark::printed<ctlark::detail::place, places_format>{tree.where(),
                                                               {}};
}

/// Whether the value that lark<grammar>::parse<text>() gives is the same tree
/// as the type that ctlark::parse<grammar, text>() gives.
template <CTLARK_STRING_INPUT grammar, CTLARK_STRING_INPUT text,
          CTLARK_STRING_INPUT start = ctlark::default_start_rule>
constexpr bool is_same_as_type() {
  const auto type = ctlark::parse<grammar, text, start>();
  const auto value = ctlark::lark<grammar, start>::template parse<text>();
  if constexpr (type.is_tree()) {
    return value.repr() == type.repr() && value.pretty() == type.pretty();
  } else {
    return value.repr() == type.repr() && value == type.value();
  }
}

#endif
