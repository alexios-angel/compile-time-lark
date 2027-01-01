#ifndef CTPARSING__TREE_TEXT__HPP
#define CTPARSING__TREE_TEXT__HPP

#include "../ctll/utilities.hpp"
#include "heap_array.hpp"
#include "node.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#include <type_traits>
#endif

// The text of a tree. Its nodes only say where they are in the text, so it has
// to be there for as long as the tree is. Most trees get a copy. With a long
// text, that can take longer than reading it, so there are two other ways:
//
//   parser.parse(std::move(text));                // the tree takes it over
//   parser.parse(ctparsing::borrowed{file_view}); // it stays where it is

namespace ctparsing {

namespace detail {

/// Whether a tree can take over an object with a text: only one that nobody
/// else needs any more, and that has more than a pointer to the text.
template <typename Text>
inline constexpr bool hands_over_a_text =
    !std::is_reference_v<Text> && !std::is_const_v<Text> &&
    std::is_convertible_v<const Text &, std::string_view> &&
    !std::is_trivially_copyable_v<Text>;

} // namespace detail

/// A text that stays as it is, and where it is, for as long as somebody uses
/// its tree. The tree only looks at it.
CTLL_EXPORT class borrowed {
public:
  explicit constexpr borrowed(
      std::string_view text CTPARSING_LIFETIMEBOUND) noexcept
      : text_(text) {}
  template <typename Text,
            std::enable_if_t<detail::hands_over_a_text<Text>, int> = 0>
  explicit borrowed(Text &&text) = delete; // It would be gone after this line.

  constexpr std::string_view text() const noexcept { return text_; }

private:
  std::string_view text_;
};

namespace detail {

template <typename Text>
inline constexpr bool needs_no_copy =
    hands_over_a_text<Text> ||
    std::is_same_v<std::remove_cv_t<std::remove_reference_t<Text>>, borrowed>;

struct text_owner {
  CTPARSING_CONSTEXPR_VECTOR text_owner() noexcept = default;
  text_owner(const text_owner &) = delete;
  text_owner &operator=(const text_owner &) = delete;
  virtual CTPARSING_CONSTEXPR_VECTOR ~text_owner() = default;
};
template <typename Text> struct owner_of final : text_owner {
  Text text;

  CTPARSING_CONSTEXPR_VECTOR explicit owner_of(Text &&from)
      : text(static_cast<Text &&>(from)) {}
};

class tree_text {
public:
  constexpr tree_text() noexcept = default;
  CTPARSING_CONSTEXPR_VECTOR explicit tree_text(std::string_view text)
      : copy_(text.data(), text.size()), text_(copy_.data(), text.size()) {}
  explicit constexpr tree_text(borrowed text) noexcept : text_(text.text()) {}
  template <typename Text, std::enable_if_t<hands_over_a_text<Text>, int> = 0>
  CTPARSING_CONSTEXPR_VECTOR explicit tree_text(Text &&text) {
    if (is_constant_evaluated()) {
      *this = tree_text{static_cast<std::string_view>(text)};
      return;
    }
    auto *const owner = new owner_of<Text>(static_cast<Text &&>(text));
    owner_ = owner;
    text_ = owner->text;
  }

  /// A copy has a text of its own.
  CTPARSING_CONSTEXPR_VECTOR tree_text(const tree_text &other)
      : tree_text(other.text_) {}
  CTPARSING_CONSTEXPR_VECTOR tree_text(tree_text &&other) noexcept {
    swap(other);
  }
  CTPARSING_CONSTEXPR_VECTOR tree_text &operator=(tree_text other) noexcept {
    swap(other);
    return *this;
  }
  CTPARSING_CONSTEXPR_VECTOR ~tree_text() { delete owner_; }

  CTPARSING_CONSTEXPR_VECTOR std::string_view view() const noexcept {
    return text_;
  }

private:
  heap_array<char> copy_{};
  text_owner *owner_ = nullptr;
  std::string_view text_{};

  CTPARSING_CONSTEXPR_VECTOR void swap(tree_text &other) noexcept {
    heap_array<char> copy = static_cast<heap_array<char> &&>(copy_);
    copy_ = static_cast<heap_array<char> &&>(other.copy_);
    other.copy_ = static_cast<heap_array<char> &&>(copy);
    text_owner *const owner = owner_;
    owner_ = other.owner_;
    other.owner_ = owner;
    const std::string_view text = text_;
    text_ = other.text_;
    other.text_ = text;
  }
};

} // namespace detail

} // namespace ctparsing

#endif
