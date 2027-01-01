#ifndef CTPARSING__LIFT__HPP
#define CTPARSING__LIFT__HPP

#include "earley.hpp"
#include "tree.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#include <utility>
#endif

// Raising the flat constexpr parse result (earley.hpp) into the
// tree<>/token<> TYPES (tree.hpp): names come from the grammar's
// tables, token values from the input, children by recursion.

namespace ctparsing::detail {

template <const auto &G, int What> struct name_text_of {
  static constexpr std::string_view name =
      What < 0 ? G.view().name_of_tree(~What) : G.view().name_of(What);

  template <std::size_t... I>
  static constexpr auto make(std::index_sequence<I...>) noexcept {
    return ctparsing::text<name[I]...>{};
  }
  using type = decltype(make(std::make_index_sequence<name.size()>{}));
};

template <const auto &In, int Off> struct input_text_of {
  template <std::size_t... I>
  static constexpr auto make(std::index_sequence<I...>) noexcept {
    return ctparsing::text<static_cast<char>(
        In[static_cast<std::size_t>(Off) + I])...>{};
  }
};

template <const auto &G, const auto &In, const auto &R, int Id>
struct lift_node {
  static constexpr stored_node node = R.nodes[Id];
  static constexpr std::make_index_sequence<static_cast<std::size_t>(
      node.is_token() ? node.end - node.begin : node.count)>
      parts{};
  template <std::size_t... I>
  static constexpr auto make_tree(std::index_sequence<I...>) noexcept {
    return ctparsing::tree<
        typename name_text_of<G, node.what>::type,
        typename lift_node<G, In, R,
                           node.first + static_cast<int>(I)>::type...>{};
  }
  static constexpr auto make() noexcept {
    if constexpr (node.is_none()) {
      return ctparsing::none{};
    } else if constexpr (node.is_token()) {
      return ctparsing::token<typename name_text_of<G, node.what>::type,
                              decltype(input_text_of<In, node.begin>::make(
                                  parts))>{};
    } else {
      return make_tree(parts);
    }
  }
  using type = decltype(make());
};

} // namespace ctparsing::detail

#endif
