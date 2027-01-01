#ifndef CTPARSING__NODE__HPP
#define CTPARSING__NODE__HPP

#include "../ctll/utilities.hpp"
#include "error.hpp"
#include "parse_memory.hpp"
#include "place.hpp"
#include "position.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <array>
#include <cstddef>
#include <string_view>
#include <type_traits>
#include <utility>
#endif

// Trees as values, with the names that Python's lark gives them:
//
//   for (const auto child : tree.children()) {
//     if (child.type() == "NUMBER") { ... child.value() ... }
//   }
//   for (const auto sum : tree.find_data("add")) { ... }
//   std::cout << tree.pretty();
//
// All of it works in a constant as well as in a program that runs. Nothing here
// is a template on the grammar, so it compiles once for all of them.

#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(clang::lifetimebound)
#define CTPARSING_LIFETIMEBOUND [[clang::lifetimebound]]
#endif
#endif
#ifndef CTPARSING_LIFETIMEBOUND
#define CTPARSING_LIFETIMEBOUND
#endif

namespace ctparsing {

CTLL_EXPORT template <typename Memory> class basic_node;
CTLL_EXPORT template <typename Memory> class child_list;
CTLL_EXPORT template <typename Memory, typename Order, typename Wanted>
class node_search;
CTLL_EXPORT template <typename Memory, typename Format> class printed;

/// A tree or a token that belongs to a tree. It is cheap to copy, and good for
/// as long as that tree is there.
CTLL_EXPORT using node = basic_node<detail::place>;

namespace detail {

/// Trees or tokens with a name. No tree has the name of a token.
struct named {
  std::string_view name;

  constexpr bool operator()(const place &at) const noexcept {
    return !at.is_none() && at.name() == name;
  }
};

struct any_tree {
  constexpr bool operator()(const place &at) const noexcept {
    return at.is_tree();
  }
};

/// Trees, or all the others, for which a user's function says yes.
template <typename Function> struct chosen;

} // namespace detail

/// A tree, a token, or the None that an optional part [x] leaves if it isn't
/// there. Its memory is either a place in somebody else's tree, or the whole
/// tree. What a temporary tree gives takes the tree along, so that
/// `for (auto child : parser.parse(text).children())` is fine.
template <typename Memory> class basic_node {
  static constexpr bool is_view = std::is_same_v<Memory, detail::place>;

public:
  constexpr explicit basic_node(Memory memory) noexcept
      : memory_(static_cast<Memory &&>(memory)) {}

  /// Copies a tree, or a part of one, so that it owns all of it.
  template <typename Other, typename Mine = Memory,
            std::enable_if_t<!std::is_same_v<Mine, Other> &&
                                 !std::is_same_v<Mine, detail::place> &&
                                 std::is_constructible_v<Mine, detail::place>,
                             int> = 0>
  CTPARSING_CONSTEXPR_VECTOR basic_node(const basic_node<Other> &tree)
      : memory_(tree.where()) {}

  /// Looks at a tree without taking it along.
  template <typename Other, typename Mine = Memory,
            std::enable_if_t<std::is_same_v<Mine, detail::place> &&
                                 !std::is_same_v<Other, detail::place>,
                             int> = 0>
  constexpr basic_node(
      const basic_node<Other> &tree CTPARSING_LIFETIMEBOUND) noexcept
      : memory_(tree.where()) {}

  constexpr bool is_tree() const noexcept { return where().is_tree(); }
  constexpr bool is_token() const noexcept { return where().is_token(); }
  constexpr bool is_none() const noexcept { return where().is_none(); }
  /// As in Python: `if (child)` asks whether it is there.
  constexpr explicit operator bool() const noexcept { return !is_none(); }

  /// The name of a tree: its rule, or its alias. Empty for all others.
  constexpr std::string_view data() const noexcept {
    return is_tree() ? where().name() : std::string_view{};
  }
  /// The name of a token's terminal. Empty for all others.
  constexpr std::string_view type() const noexcept {
    return is_token() ? where().name() : std::string_view{};
  }

  /// The text of a token.
  constexpr std::string_view value() const & {
    if (is_tree()) {
      detail::a_tree_has_no_value();
    }
    if (is_none()) {
      detail::an_optional_part_that_is_not_there_has_no_value();
    }
    return where().source();
  }
  constexpr auto value() && {
    const std::string_view text = value_of_lvalue();
    if constexpr (is_view) {
      return text;
    } else {
      return print(static_cast<Memory &&>(memory_), detail::value_format{});
    }
  }
  constexpr operator std::string_view() const { return value_of_lvalue(); }

  constexpr child_list<detail::place> children() const & noexcept;
  constexpr child_list<Memory> children() && noexcept {
    return child_list<Memory>{static_cast<Memory &&>(memory_)};
  }
  /// All children at once: `const auto [left, right] = sum.children<2>();`
  /// It is an error if there are more or less.
  template <std::size_t Count>
  constexpr std::array<node, Count> children() const & {
    if (children().size() != Count) {
      detail::a_tree_has_other_children(Count, children().size());
    }
    return unpack(std::make_index_sequence<Count>{});
  }
  template <std::size_t Count> constexpr std::array<node, Count> children() && {
    static_assert(
        is_view, "ctparsing: give the tree a name first, as its children would "
                 "be gone after this line");
    return static_cast<const basic_node &>(*this).template children<Count>();
  }

  /// All trees below this one and itself, children before their parents.
  constexpr auto iter_subtrees() const & noexcept {
    return search<detail::children_first>(where(), detail::any_tree{});
  }
  constexpr auto iter_subtrees() && noexcept {
    return search<detail::children_first>(static_cast<Memory &&>(memory_),
                                          detail::any_tree{});
  }
  /// The same, parents before their children.
  constexpr auto iter_subtrees_topdown() const & noexcept {
    return search<detail::parents_first>(where(), detail::any_tree{});
  }
  constexpr auto iter_subtrees_topdown() && noexcept {
    return search<detail::parents_first>(static_cast<Memory &&>(memory_),
                                         detail::any_tree{});
  }

  /// All trees with a name, in the order of iter_subtrees().
  constexpr auto find_data(std::string_view data) const & noexcept {
    return search<detail::children_first>(where(), tree_named(data));
  }
  constexpr auto find_data(std::string_view data) && noexcept {
    const detail::named wanted = tree_named(data);
    return search<detail::children_first>(static_cast<Memory &&>(memory_),
                                          wanted);
  }
  /// All tokens of a terminal, from the left to the right.
  constexpr auto find_token(std::string_view type) const & noexcept {
    return search<detail::parents_first>(where(), token_named(type));
  }
  constexpr auto find_token(std::string_view type) && noexcept {
    const detail::named wanted = token_named(type);
    return search<detail::parents_first>(static_cast<Memory &&>(memory_),
                                         wanted);
  }

  /// All trees for which a function says yes, in the order of iter_subtrees().
  template <typename Function>
  constexpr auto find_pred(Function function) const & {
    return search<detail::children_first>(
        where(),
        detail::chosen<Function>{static_cast<Function &&>(function), false});
  }
  template <typename Function> constexpr auto find_pred(Function function) && {
    return search<detail::children_first>(
        static_cast<Memory &&>(memory_),
        detail::chosen<Function>{static_cast<Function &&>(function), false});
  }
  /// All tokens, and each None, for which a function says yes, from the left to
  /// the right.
  template <typename Function>
  constexpr auto scan_values(Function function) const & {
    return search<detail::parents_first>(
        where(),
        detail::chosen<Function>{static_cast<Function &&>(function), true});
  }
  template <typename Function>
  constexpr auto scan_values(Function function) && {
    return search<detail::parents_first>(
        static_cast<Memory &&>(memory_),
        detail::chosen<Function>{static_cast<Function &&>(function), true});
  }

  /// Where it begins in the text, in bytes from 0. A tree begins with its first
  /// token, also when that isn't one of its children.
  constexpr std::size_t start_pos() const noexcept {
    return static_cast<std::size_t>(where().nodes[where().id].begin);
  }
  /// The place behind it.
  constexpr std::size_t end_pos() const noexcept {
    return static_cast<std::size_t>(where().nodes[where().id].end);
  }
  /// Lines and columns count from 1, and a column is a character.
  constexpr std::size_t line() const noexcept { return start().line; }
  constexpr std::size_t column() const noexcept { return start().column; }
  constexpr std::size_t end_line() const noexcept { return end().line; }
  constexpr std::size_t end_column() const noexcept { return end().column; }

  /// What Python's repr() gives:
  /// `Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])`
  constexpr auto repr() const & noexcept {
    return print(where(), detail::repr_format{});
  }
  constexpr auto repr() && noexcept {
    return print(static_cast<Memory &&>(memory_), detail::repr_format{});
  }
  /// A line for each node, with its children below it, further to the right.
  constexpr auto pretty(std::string_view indent = "  ") const & noexcept {
    return print(where(), detail::pretty_format{indent});
  }
  constexpr auto pretty(std::string_view indent = "  ") && noexcept {
    return print(static_cast<Memory &&>(memory_),
                 detail::pretty_format{indent});
  }

  /// What ctparsing itself needs to know.
  constexpr detail::place where() const noexcept { return memory_.where(); }

private:
  Memory memory_;

  constexpr std::string_view value_of_lvalue() const { return value(); }

  constexpr source_position start() const noexcept {
    return where().locate(where().nodes[where().id].begin);
  }
  constexpr source_position end() const noexcept {
    return where().locate(where().nodes[where().id].end);
  }

  template <std::size_t... I>
  constexpr std::array<node, sizeof...(I)>
  unpack(std::index_sequence<I...>) const noexcept {
    const detail::place at = where();
    return {node{at.rooted(at.first_child() + static_cast<int>(I))}...};
  }

  // These take the name from the grammar, which stays, and not the caller's.
  constexpr detail::named tree_named(std::string_view name) const noexcept {
    return {where().grammar->find_tree(name)};
  }
  constexpr detail::named token_named(std::string_view name) const noexcept {
    return {where().grammar->find_terminal(name)};
  }

  template <typename Order, typename Tree, typename Wanted>
  static constexpr node_search<Tree, Order, Wanted>
  search(Tree kept, Wanted wanted) noexcept {
    return node_search<Tree, Order, Wanted>{static_cast<Tree &&>(kept),
                                            static_cast<Wanted &&>(wanted)};
  }
  template <typename Tree, typename Format>
  static constexpr printed<Tree, Format> print(Tree kept,
                                               Format format) noexcept {
    return printed<Tree, Format>{static_cast<Tree &&>(kept), format};
  }
};

/// Two trees are equal if they have the same names, texts and children.
CTLL_EXPORT template <typename One, typename Other>
constexpr bool operator==(const basic_node<One> &a,
                          const basic_node<Other> &b) noexcept {
  return detail::is_same_tree(a.where(), b.where());
}
/// A token is equal to its text, and nothing else is.
CTLL_EXPORT template <typename Memory>
constexpr bool operator==(const basic_node<Memory> &a,
                          std::string_view text) noexcept {
  return a.is_token() && a.where().source() == text;
}

#if __cplusplus < 202002L // later compilers find these themselves
CTLL_EXPORT template <typename Memory>
constexpr bool operator==(std::string_view text,
                          const basic_node<Memory> &a) noexcept {
  return a == text;
}
CTLL_EXPORT template <typename Memory>
constexpr bool operator!=(const basic_node<Memory> &a,
                          std::string_view text) noexcept {
  return !(a == text);
}
CTLL_EXPORT template <typename Memory>
constexpr bool operator!=(std::string_view text,
                          const basic_node<Memory> &a) noexcept {
  return !(a == text);
}
CTLL_EXPORT template <typename One, typename Other>
constexpr bool operator!=(const basic_node<One> &a,
                          const basic_node<Other> &b) noexcept {
  return !(a == b);
}
#endif

/// Goes through the children of a tree.
CTLL_EXPORT class child_iterator {
public:
  /// What `it->` needs, as nothing but the iterator has the node.
  struct arrow {
    node at;
    constexpr const node *operator->() const noexcept { return &at; }
  };
  using iterator_category = std::input_iterator_tag; // *it isn't a reference
  using iterator_concept = std::forward_iterator_tag;
  using value_type = node;
  using difference_type = std::ptrdiff_t;
  using pointer = arrow;
  using reference = node;

  constexpr child_iterator() noexcept = default;
  constexpr explicit child_iterator(const detail::place &at) noexcept
      : at_(at) {}

  constexpr node operator*() const noexcept { return node{at_}; }
  constexpr arrow operator->() const noexcept { return arrow{node{at_}}; }
  constexpr child_iterator &operator++() noexcept {
    ++at_.id;
    return *this;
  }
  constexpr child_iterator operator++(int) noexcept {
    const child_iterator before = *this;
    ++at_.id;
    return before;
  }
  friend constexpr bool operator==(const child_iterator &a,
                                   const child_iterator &b) noexcept {
    return a.at_.id == b.at_.id;
  }
  friend constexpr bool operator!=(const child_iterator &a,
                                   const child_iterator &b) noexcept {
    return a.at_.id != b.at_.id;
  }

private:
  detail::place at_{};
};

/// The children of a tree. As in Python, `children[-1]` is the last one.
template <typename Memory> class child_list {
public:
  using value_type = node;
  using iterator = child_iterator;
  using const_iterator = child_iterator;

  constexpr explicit child_list(Memory memory) noexcept
      : memory_(static_cast<Memory &&>(memory)),
        first_(memory_.where().first_child()),
        count_(memory_.where().child_count()) {}

  constexpr std::size_t size() const noexcept {
    return static_cast<std::size_t>(count_);
  }
  constexpr bool empty() const noexcept { return count_ == 0; }
  constexpr iterator begin() const noexcept {
    return iterator{memory_.where().rooted(first_)};
  }
  constexpr iterator end() const noexcept {
    return iterator{memory_.where().rooted(first_ + count_)};
  }

  template <typename Index> constexpr node operator[](Index index) const & {
    return node{memory_.where().rooted(find(index))};
  }
  template <typename Index>
  constexpr basic_node<Memory> operator[](Index index) && {
    const int id = find(index);
    return basic_node<Memory>{static_cast<Memory &&>(memory_).rooted(id)};
  }
  constexpr node front() const & { return (*this)[0]; }
  constexpr node back() const & { return (*this)[-1]; }
  constexpr basic_node<Memory> front() && {
    return static_cast<child_list &&>(*this)[0];
  }
  constexpr basic_node<Memory> back() && {
    return static_cast<child_list &&>(*this)[-1];
  }

  /// As `children[from:to]` in Python, where numbers can be negative and too
  /// large as well.
  constexpr child_list slice(std::ptrdiff_t from,
                             std::ptrdiff_t to) const noexcept {
    child_list part = *this;
    const int begin = clamp(from);
    const int end = clamp(to);
    part.first_ += begin;
    part.count_ = end > begin ? end - begin : 0;
    return part;
  }
  /// As `children[from:]`.
  constexpr child_list slice(std::ptrdiff_t from) const noexcept {
    return slice(from, count_);
  }

private:
  Memory memory_;
  int first_;
  int count_;

  template <typename Index> constexpr int find(Index index) const {
    static_assert(std::is_integral_v<Index>);
    const auto number = static_cast<std::ptrdiff_t>(index);
    const std::ptrdiff_t at = number < 0 ? number + count_ : number;
    if (at < 0 || at >= count_) {
      detail::a_tree_has_no_child(number, size());
    }
    return first_ + static_cast<int>(at);
  }
  constexpr int clamp(std::ptrdiff_t number) const noexcept {
    const std::ptrdiff_t at = number < 0 ? number + count_ : number;
    return at < 0 ? 0 : at > count_ ? count_ : static_cast<int>(at);
  }
};

/// The nodes that a search finds. It looks for the next one when it is asked.
template <typename Memory, typename Order, typename Wanted> class node_search {
public:
  class iterator {
  public:
    using iterator_category = std::input_iterator_tag;
    using iterator_concept = std::forward_iterator_tag;
    using value_type = node;
    using difference_type = std::ptrdiff_t;
    using pointer = child_iterator::arrow;
    using reference = node;

    constexpr iterator() noexcept = default;
    constexpr iterator(const node_search *all, int id) : all_(all), id_(id) {
      skip_others();
    }

    constexpr node operator*() const noexcept { return node{all_->at(id_)}; }
    constexpr pointer operator->() const noexcept { return pointer{**this}; }
    constexpr iterator &operator++() {
      id_ = Order::next(all_->memory_.where(), id_);
      skip_others();
      return *this;
    }
    constexpr iterator operator++(int) {
      const iterator before = *this;
      ++*this;
      return before;
    }
    friend constexpr bool operator==(const iterator &a,
                                     const iterator &b) noexcept {
      return a.id_ == b.id_;
    }
    friend constexpr bool operator!=(const iterator &a,
                                     const iterator &b) noexcept {
      return a.id_ != b.id_;
    }

  private:
    const node_search *all_ = nullptr;
    int id_ = detail::none;

    constexpr void skip_others() {
      while (id_ != detail::none && !all_->wanted_(all_->at(id_))) {
        id_ = Order::next(all_->memory_.where(), id_);
      }
    }
  };
  using const_iterator = iterator;
  using value_type = node;

  constexpr node_search(Memory memory, Wanted wanted) noexcept
      : memory_(static_cast<Memory &&>(memory)),
        wanted_(static_cast<Wanted &&>(wanted)) {}

  constexpr iterator begin() const {
    return iterator{this, Order::first(memory_.where())};
  }
  constexpr iterator end() const noexcept { return iterator{}; }
  constexpr bool empty() const { return begin() == end(); }

  /// The first one, as next(tree.find_data("add")) in Python.
  constexpr node front() const & { return node{at(first())}; }
  constexpr basic_node<Memory> front() && {
    const int id = first();
    return basic_node<Memory>{static_cast<Memory &&>(memory_).rooted(id)};
  }

private:
  Memory memory_;
  Wanted wanted_;

  constexpr detail::place at(int id) const noexcept {
    return memory_.where().rooted(id);
  }
  constexpr int first() const {
    const iterator found = begin();
    if (found == end()) {
      detail::nothing_was_found();
    }
    return (*found).where().id;
  }
};

/// What repr(), pretty() and, for a temporary tree, value() give. It is a text
/// that isn't written yet. It can be compared and written to a stream, and
/// turns into a std::string.
template <typename Memory, typename Format> class printed {
public:
  constexpr printed(Memory memory, Format format) noexcept
      : memory_(static_cast<Memory &&>(memory)), format_(format) {}

  constexpr std::size_t size() const noexcept {
    detail::count_sink out{};
    write_to(out);
    return out.size;
  }
  /// Gives the text to out.put(std::string_view), piece by piece.
  template <typename Sink> constexpr void write_to(Sink &out) const {
    format_(out, memory_.where());
  }
  /// To a std::string, or anything else that one can append a text to.
  template <
      typename String,
      typename = decltype(std::declval<String &>().append(std::string_view{}))>
  operator String() const {
    String text;
    text.reserve(size());
    append_sink<String> out{text};
    write_to(out);
    return text;
  }

  friend constexpr bool operator==(const printed &a,
                                   std::string_view b) noexcept {
    detail::compare_sink out{b};
    a.write_to(out);
    return out.is_same && out.rest.empty();
  }
#if __cplusplus < 202002L
  friend constexpr bool operator==(std::string_view a,
                                   const printed &b) noexcept {
    return b == a;
  }
  friend constexpr bool operator!=(const printed &a,
                                   std::string_view b) noexcept {
    return !(a == b);
  }
  friend constexpr bool operator!=(std::string_view a,
                                   const printed &b) noexcept {
    return !(b == a);
  }
#endif

private:
  template <typename String> struct append_sink {
    String &text;
    void put(std::string_view more) { text.append(more); }
  };

  Memory memory_;
  Format format_;
};

/// Writes to std::cout and other streams.
CTLL_EXPORT template <typename Stream, typename Memory, typename Format,
                      typename = decltype(std::declval<Stream &>().write("",
                                                                         0))>
Stream &operator<<(Stream &out, const printed<Memory, Format> &text) {
  detail::stream_sink<Stream> to{out};
  text.write_to(to);
  return out;
}
/// As print() in Python: a token as its text, and all others as their repr().
CTLL_EXPORT template <typename Stream, typename Memory,
                      typename = decltype(std::declval<Stream &>().write("",
                                                                         0))>
Stream &operator<<(Stream &out, const basic_node<Memory> &a) {
  detail::stream_sink<Stream> to{out};
  if (a.is_token()) {
    to.put(a.value());
  } else {
    a.repr().write_to(to);
  }
  return out;
}

namespace detail {

template <typename Function> struct chosen {
  Function function;
  bool is_leaf;

  constexpr bool operator()(const place &at) const {
    return at.is_tree() != is_leaf && static_cast<bool>(function(node{at}));
  }
};

} // namespace detail

template <typename Memory>
constexpr child_list<detail::place>
basic_node<Memory>::children() const & noexcept {
  return child_list<detail::place>{where()};
}

} // namespace ctparsing

#endif
