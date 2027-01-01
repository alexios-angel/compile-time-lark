#ifndef CTPARSING__TREE__HPP
#define CTPARSING__TREE__HPP

#include "../ctll/fixed_string.hpp"
#include "../ctll/utilities.hpp"
#include "output.hpp"
#include "text.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#include <type_traits>
#endif

// The parse tree a parse produces, shaped like lark's: Tree nodes with
// a data name and children, Token leaves with a terminal type and a
// value, and a None for what an optional part [x] would have left. The
// whole tree is a TYPE - every name, value and nesting level is encoded
// in template parameters - so the objects are empty and every accessor
// is constexpr and static.
//
// repr() and pretty() write what Python's repr(tree) and tree.pretty() do:
//
//   Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])
//
// Both are constants.

// Texts are template arguments. C++17 can't take a text itself, only a
// reference to a constexpr ctll::fixed_string that is a global variable.
#if CTLL_CNTTP_COMPILER_CHECK
#define CTPARSING_STRING_INPUT ctll::fixed_string
#else
#define CTPARSING_STRING_INPUT const auto &
#endif

namespace ctparsing {

enum class kind { tree, token, none };

/// What an optional part [x] leaves in a tree if it isn't there.
struct none {
  static constexpr ctparsing::kind node_kind = kind::none;

  static constexpr bool is_token() noexcept { return false; }
  static constexpr bool is_tree() noexcept { return false; }
  static constexpr bool is_none() noexcept { return true; }
  static constexpr std::string_view repr() noexcept { return "None"; }
};

template <typename Type, typename Value> struct token;
template <typename Data, typename... Children> struct tree;

namespace detail {

template <std::size_t Index, typename Head, typename... Tail>
constexpr auto nth() noexcept {
  if constexpr (Index == 0) {
    return Head{};
  } else {
    return nth<Index - 1, Tail...>();
  }
}

// compare a compile-time key against a text type's content
template <CTPARSING_STRING_INPUT Key, typename Text>
constexpr bool text_matches() noexcept {
  constexpr auto view = Text::view();
  if (Key.size() != view.size()) {
    return false;
  }
  for (std::size_t i = 0; i < view.size(); ++i) {
    if (static_cast<char32_t>(static_cast<unsigned char>(view[i])) != Key[i]) {
      return false;
    }
  }
  return true;
}

template <typename Sink> constexpr void put_repr(Sink &out, ctparsing::none) {
  out.put(ctparsing::none::repr());
}

template <typename Sink, typename Type, typename Value>
constexpr void put_repr(Sink &out, token<Type, Value>) {
  out.put("Token(");
  put_quoted(out, Type::view());
  out.put(", ");
  put_quoted(out, Value::view());
  out.put(")");
}

template <typename Sink, typename Data, typename... Children>
constexpr void put_repr(Sink &out, tree<Data, Children...>) {
  out.put("Tree(");
  put_quoted(out, Data::view());
  out.put(", [");
  [[maybe_unused]] std::string_view between;
  ((out.put(between), put_repr(out, Children{}), between = ", "), ...);
  out.put("])");
}

/// The text of a token, or None.
template <typename Type, typename Value>
constexpr std::string_view label_of(token<Type, Value>) noexcept {
  return Value::view();
}
constexpr std::string_view label_of(ctparsing::none) noexcept {
  return ctparsing::none::repr();
}

template <typename Sink, typename Leaf>
constexpr void put_pretty(Sink &out, Leaf leaf, std::size_t level) {
  put_times(out, "  ", level);
  out.put(label_of(leaf));
  out.put("\n");
}

template <typename Sink, typename Data, typename... Children>
constexpr void put_pretty(Sink &out, tree<Data, Children...>,
                          std::size_t level) {
  put_times(out, "  ", level);
  out.put(Data::view());
  if constexpr (sizeof...(Children) == 1 && (!Children::is_tree() && ...)) {
    out.put("\t");
    (out.put(label_of(Children{})), ...);
    out.put("\n");
  } else {
    out.put("\n");
    (put_pretty(out, Children{}, level + 1), ...);
  }
}

template <typename Node> struct repr_writer {
  template <typename Sink> static constexpr void write(Sink &out) {
    put_repr(out, Node{});
  }
};
template <typename Node> struct pretty_writer {
  template <typename Sink> static constexpr void write(Sink &out) {
    put_pretty(out, Node{}, 0);
  }
};

} // namespace detail

// --- Token: a terminal match; type() is the terminal name

template <typename Type, typename Value> struct token {
  static constexpr ctparsing::kind node_kind = kind::token;
  using type_type = Type;
  using value_type = Value;

  static constexpr bool is_token() noexcept { return true; }
  static constexpr bool is_tree() noexcept { return false; }
  static constexpr bool is_none() noexcept { return false; }
  static constexpr std::string_view type() noexcept { return Type::view(); }
  static constexpr std::string_view value() noexcept { return Value::view(); }
  static constexpr std::size_t size() noexcept { return Value::size(); }
  // Token('WORD', 'Hello')
  static constexpr std::string_view repr() noexcept {
    return detail::written<detail::repr_writer<token>>::view;
  }

  constexpr operator std::string_view() const noexcept { return value(); }
  friend constexpr bool operator==(token, std::string_view rhs) noexcept {
    return value() == rhs;
  }
  friend constexpr bool operator==(std::string_view lhs, token) noexcept {
    return lhs == value();
  }
#if __cplusplus < 202002L
  friend constexpr bool operator!=(token, std::string_view rhs) noexcept {
    return value() != rhs;
  }
  friend constexpr bool operator!=(std::string_view lhs, token) noexcept {
    return lhs != value();
  }
#endif
};

// --- Tree: a rule match; data() names the rule (or its -> alias)

template <typename Data, typename... Children> struct tree {
  static constexpr ctparsing::kind node_kind = kind::tree;
  using data_type = Data;

  static constexpr bool is_token() noexcept { return false; }
  static constexpr bool is_tree() noexcept { return true; }
  static constexpr bool is_none() noexcept { return false; }
  static constexpr std::string_view data() noexcept { return Data::view(); }

  static constexpr std::size_t child_count() noexcept {
    return sizeof...(Children);
  }
  static constexpr bool empty() noexcept { return sizeof...(Children) == 0; }
  template <std::size_t Index> static constexpr auto child() noexcept {
    static_assert(Index < sizeof...(Children),
                  "ctparsing: child index out of range");
    return detail::nth<Index, Children...>();
  }

  // --- child trees by data name (get: first match, a compile error
  // when absent)

  template <CTPARSING_STRING_INPUT Name>
  static constexpr bool contains() noexcept {
    return (child_matches<Name, Children>() || ...);
  }
  template <CTPARSING_STRING_INPUT Name>
  static constexpr std::size_t count() noexcept {
    return (static_cast<std::size_t>(child_matches<Name, Children>()) + ... +
            0);
  }
  template <CTPARSING_STRING_INPUT Name> static constexpr auto get() noexcept {
    static_assert((child_matches<Name, Children>() || ...),
                  "ctparsing: no child tree with this data");
    return find_child<Name, Children...>();
  }

  // Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])
  static constexpr std::string_view repr() noexcept {
    return detail::written<detail::repr_writer<tree>>::view;
  }
  // a line for each node, with its children below it, further to the right
  static constexpr std::string_view pretty() noexcept {
    return detail::written<detail::pretty_writer<tree>>::view;
  }

private:
  template <CTPARSING_STRING_INPUT Name, typename Child>
  static constexpr bool child_matches() noexcept {
    if constexpr (Child::node_kind == kind::tree) {
      return detail::text_matches<Name, typename Child::data_type>();
    } else {
      return false;
    }
  }

  template <CTPARSING_STRING_INPUT Name, typename Head, typename... Tail>
  static constexpr auto find_child() noexcept {
    if constexpr (child_matches<Name, Head>()) {
      return Head{};
    } else {
      return find_child<Name, Tail...>();
    }
  }
};

// compile-time iteration over a tree's children, each with its own type
CTLL_EXPORT template <typename F, typename Data, typename... Children>
constexpr void for_each_child(tree<Data, Children...>, F &&f) {
  (f(Children{}), ...);
}

} // namespace ctparsing

#endif
