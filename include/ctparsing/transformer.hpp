#ifndef CTPARSING__TRANSFORMER__HPP
#define CTPARSING__TRANSFORMER__HPP

#include "../ctll/utilities.hpp"
#include "node.hpp"
#include "numbers.hpp"
#include "parse_memory.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#endif

// Makes something else of a tree, from its leaves up to its root, as the
// Transformer of Python's lark does:
//
//   constexpr auto calculate = ctparsing::transformer<double>(
//       "add", [](double a, double b) { return a + b; },
//       "mul", [](double a, double b) { return a * b; },
//       "NUMBER", ctparsing::to<double>);
//
//   static_assert(calculate.transform(parser.parse("1 + 2 * 3")) == 7);
//
// It needs no recursion, so a tree can be as deep as it likes.

namespace ctparsing {

CTLL_EXPORT template <typename Result> class values;

namespace detail {

[[noreturn]] inline void no_function_makes_a_value_of(std::string_view name) {
  fail_with("ctparsing: the transformer has no function for '", name, "'");
}
[[noreturn]] inline void
a_function_takes_other_children(std::string_view name) {
  fail_with("ctparsing: the function for '", name,
            "' doesn't take as many children as there are");
}

/// What became of a node. It has no value if there is no function for it.
template <typename Result> struct outcome {
  Result value{};
  int id = none;
  bool has_value = false;

  constexpr Result &get(const place &tree) {
    if (!has_value) {
      const place at = tree.rooted(id);
      if (at.is_none()) {
        an_optional_part_that_is_not_there_has_no_value();
      }
      no_function_makes_a_value_of(at.name());
    }
    return value;
  }
};

/// What a function gets for a child. It is the child, and turns into the value
/// that was made of it if the function asks for that. A std::optional of it is
/// empty for an optional part [x] that isn't there.
template <typename Result> class argument : public node {
public:
  constexpr argument(outcome<Result> &made, const place &tree) noexcept
      : node(tree.rooted(made.id)), made_(&made) {}

  constexpr operator Result() const {
    return static_cast<Result &&>(made_->get(where()));
  }
  // Neither const nor a template, so that it comes before the constructor of
  // std::optional that takes everything.
  constexpr operator std::optional<Result>() && {
    return is_none() ? std::nullopt
                     : std::optional<Result>{
                           static_cast<Result &&>(made_->get(where()))};
  }

private:
  outcome<Result> *made_;
};

/// The same, as often as there are numbers.
template <typename Result, std::size_t> using argument_at = argument<Result>;

inline constexpr std::size_t most_arguments = 8;
using argument_counts = std::make_index_sequence<most_arguments + 1>;

template <typename Function, typename Result, std::size_t... I>
constexpr bool takes(std::index_sequence<I...>) noexcept {
  return std::is_invocable_v<const Function &, argument_at<Result, I>...>;
}
template <typename Function, typename Result, std::size_t... Count>
constexpr bool takes_any(std::index_sequence<Count...>) noexcept {
  return (takes<Function, Result>(std::make_index_sequence<Count>{}) || ...);
}

/// Calls a function with the children of a tree, or with a token.
template <typename Result> struct call {
  outcome<Result> *children;
  std::size_t count;
  place at;
  outcome<Result> made{};

  template <typename Function>
  constexpr void operator()(const Function &function) {
    if constexpr (takes_any<Function, Result>(argument_counts{})) {
      with_each(function, argument_counts{});
    } else {
      static_assert(std::is_invocable_v<const Function &, values<Result>>,
                    "ctparsing: this function takes none of what a transformer "
                    "can give: up to 8 children, each as a value, a "
                    "ctparsing::node or a std::string_view, or "
                    "ctparsing::values<Result> for all of them");
      made.value = function(values<Result>{children, count, at});
      made.has_value = true;
    }
  }

private:
  template <typename Function, std::size_t... Count>
  constexpr void with_each(const Function &function,
                           std::index_sequence<Count...>) {
    made.has_value = ((count == Count &&
                       with(function, std::make_index_sequence<Count>{})) ||
                      ...);
    if (!made.has_value) {
      a_function_takes_other_children(at.name());
    }
  }
  template <typename Function, std::size_t... I>
  constexpr bool with([[maybe_unused]] const Function &function,
                      std::index_sequence<I...> all) {
    if constexpr (takes<Function, Result>(all)) {
      made.value = function(argument<Result>{children[I], at}...);
      return true;
    } else {
      return false;
    }
  }
};

/// A function with the name of what it is for, and all others behind it.
template <typename Function, typename Rest> struct named_function {
  std::string_view name;
  Function function;
  Rest rest;

  template <typename Call> constexpr void find(Call &call) const {
    if (call.at.name() == name) {
      call(function);
    } else {
      rest.find(call);
    }
  }
};
struct no_function {
  template <typename Call> constexpr void find(Call &) const noexcept {}
};

constexpr no_function name_functions() noexcept { return {}; }
template <typename Function, typename... Rest>
constexpr auto name_functions(std::string_view name, Function function,
                              Rest... rest) {
  auto others = name_functions(static_cast<Rest &&>(rest)...);
  return named_function<Function, decltype(others)>{
      name, static_cast<Function &&>(function),
      static_cast<decltype(others) &&>(others)};
}

/// How many outcomes there are at once at most, if each tree takes those of its
/// children away.
constexpr std::size_t most_outcomes(const place &root) noexcept {
  std::ptrdiff_t count = 0;
  std::ptrdiff_t most = 0;
  for (int id = children_first::first(root); id != none;
       id = children_first::next(root, id)) {
    count += 1 - root.nodes[id].count;
    most = count > most ? count : most;
  }
  return static_cast<std::size_t>(most);
}

/// Goes from the leaves to the root. The outcomes of the children of a tree are
/// always on the top of the stack.
template <typename Result, typename Functions>
constexpr Result transform_with(outcome<Result> *stack,
                                const Functions &functions, const place &root) {
  std::size_t count = 0;
  for (int id = children_first::first(root); id != none;
       id = children_first::next(root, id)) {
    const place at = root.rooted(id);
    const auto children = static_cast<std::size_t>(at.child_count());
    outcome<Result> itself{};
    itself.id = id;
    call<Result> next{at.is_token() ? &itself : stack + (count - children),
                      at.is_token() ? 1 : children, at};
    functions.find(next); // None has no name, so it finds none for it
    next.made.id = id;
    count -= children;
    stack[count] = static_cast<outcome<Result> &&>(next.made);
    ++count;
  }
  return static_cast<Result &&>(stack[0].get(root));
}

template <typename Result, typename Functions>
CTPARSING_CONSTEXPR_VECTOR Result transform_on_heap(const Functions &functions,
                                                    const place &root) {
  std::vector<outcome<Result>> stack(most_outcomes(root));
  return transform_with(stack.data(), functions, root);
}

/// For constants where a std::vector can't be in one. A compiler stops at a
/// tree that needs more than that.
template <typename Result, typename Functions>
constexpr Result transform_in_array(const Functions &functions,
                                    const place &root) {
  outcome<Result> stack[1024]{};
  return transform_with(stack, functions, root);
}

} // namespace detail

/// The values of all children of a tree, for functions that take any number of
/// them. They can be changed, and moved away.
template <typename Result> class values {
public:
  class iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = Result;
    using difference_type = std::ptrdiff_t;
    using pointer = Result *;
    using reference = Result &;

    constexpr iterator() noexcept = default;
    constexpr iterator(const values *all, std::size_t at) noexcept
        : all_(all), at_(at) {}

    constexpr Result &operator*() const { return (*all_)[at_]; }
    constexpr Result *operator->() const { return &(*all_)[at_]; }
    constexpr iterator &operator++() noexcept {
      ++at_;
      return *this;
    }
    constexpr iterator operator++(int) noexcept {
      const iterator before = *this;
      ++at_;
      return before;
    }
    friend constexpr bool operator==(const iterator &a,
                                     const iterator &b) noexcept {
      return a.at_ == b.at_;
    }
    friend constexpr bool operator!=(const iterator &a,
                                     const iterator &b) noexcept {
      return a.at_ != b.at_;
    }

  private:
    const values *all_ = nullptr;
    std::size_t at_ = 0;
  };
  using value_type = Result;
  using const_iterator = iterator;

  constexpr values(detail::outcome<Result> *first, std::size_t count,
                   const detail::place &at) noexcept
      : first_(first), count_(count), at_(at) {}

  constexpr std::size_t size() const noexcept { return count_; }
  constexpr bool empty() const noexcept { return count_ == 0; }
  constexpr iterator begin() const noexcept { return {this, 0}; }
  constexpr iterator end() const noexcept { return {this, count_}; }
  constexpr Result &operator[](std::size_t i) const {
    return first_[i].get(at_);
  }

private:
  detail::outcome<Result> *first_;
  std::size_t count_;
  detail::place at_;
};

/// What ctparsing::transformer<Result>(...) gives.
CTLL_EXPORT template <typename Result, typename Functions>
class tree_transformer {
  static_assert(
      std::is_default_constructible_v<Result>,
      "ctparsing: a transformer keeps values that are not made yet, so "
      "their type needs a constructor without arguments. Take "
      "std::optional of it if it has none");

public:
  constexpr explicit tree_transformer(Functions functions)
      : functions_(static_cast<Functions &&>(functions)) {}

  /// What the function for the root gives.
  constexpr Result transform(const node &tree) const {
#ifndef __cpp_lib_constexpr_vector
    if (detail::is_constant_evaluated()) {
      return detail::transform_in_array<Result>(functions_, tree.where());
    }
#endif
    return detail::transform_on_heap<Result>(functions_, tree.where());
  }

private:
  Functions functions_;
};

/// A transformer with a function for each name of a rule, an alias or a
/// terminal, which makes a Result of it.
///
/// The function for a tree takes each child as an argument, and that for a
/// token takes the token. An argument of the type Result is the value that was
/// made of the child. As a ctparsing::node it is the child as it is in the
/// tree, and as a std::string_view its text. A function that takes any number
/// of children has one argument of the type ctparsing::values<Result>.
///
/// A tree or a token without a function has no value. That is an error only if
/// somebody asks for it.
CTLL_EXPORT template <typename Result, typename... NamesAndFunctions>
constexpr auto transformer(NamesAndFunctions... names_and_functions) {
  static_assert(sizeof...(NamesAndFunctions) % 2 == 0,
                "ctparsing: each function needs a name before it");
  auto functions = detail::name_functions(
      static_cast<NamesAndFunctions &&>(names_and_functions)...);
  return tree_transformer<Result, decltype(functions)>{
      static_cast<decltype(functions) &&>(functions)};
}

} // namespace ctparsing

#endif
