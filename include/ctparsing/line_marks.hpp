#ifndef CTPARSING__LINE_MARKS__HPP
#define CTPARSING__LINE_MARKS__HPP

#include "parse_memory.hpp"
#include "position.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <new>
#include <string_view>
#if defined(_MSC_VER) && !defined(__clang__)
#include <atomic>
#endif
#endif

// The lines and columns of a long text. Counting them from its begin for each
// node would take the square of its length, and most programs never ask for
// one. So the first one who asks makes marks for all of the text.

namespace ctparsing::detail {

/// The position of each `mark_distance`-th byte of a text. Several threads may
/// ask at once.
class line_marks {
public:
  constexpr line_marks() noexcept = default;
  explicit constexpr line_marks(std::size_t length) noexcept
      : length_(length) {}
  /// A copy makes its own ones when somebody asks it.
  constexpr line_marks(const line_marks &other) noexcept
      : length_(other.length_) {}
  CTPARSING_CONSTEXPR_VECTOR line_marks &
  operator=(const line_marks &other) noexcept {
    forget();
    length_ = other.length_;
    return *this;
  }
  CTPARSING_CONSTEXPR_VECTOR ~line_marks() { forget(); }

  /// The line and the column of a byte of the text. In a constant, and without
  /// memory for marks, this counts all that comes before it.
  CTPARSING_CONSTEXPR_VECTOR source_position
  locate(const char *text, std::size_t at) const noexcept {
    source_position from{};
    if (!is_constant_evaluated() && at >= mark_distance && at <= length_) {
      const source_position *const known = load();
      const source_position *const all = known != nullptr ? known : make(text);
      from = all != nullptr ? all[at / mark_distance] : from;
    }
    return ctparsing::locate(std::string_view{text, at}, at, from);
  }

private:
  static constexpr std::size_t mark_distance = 256;
  std::size_t length_ = 0;

  /// Gives nullptr if there is no memory.
  const source_position *make(const char *text) const noexcept {
    const std::size_t count = length_ / mark_distance + 1;
    source_position *const all = new (std::nothrow) source_position[count];
    for (std::size_t i = 1; all != nullptr && i < count; ++i) {
      const std::size_t at = i * mark_distance;
      all[i] = ctparsing::locate(std::string_view{text, at}, at, all[i - 1]);
    }
    const source_position *const first = keep(all);
    if (first != all) {
      delete[] all; // another thread was quicker
    }
    return first;
  }

  CTPARSING_CONSTEXPR_VECTOR void forget() noexcept {
    if (!is_constant_evaluated()) {
      delete[] load();
      store(nullptr);
    }
  }

#if defined(_MSC_VER) && !defined(__clang__)
  // The others have builtins for this, and read <atomic> for a long time.
  mutable std::atomic<const source_position *> marks_{nullptr};

  const source_position *load() const noexcept {
    return marks_.load(std::memory_order_acquire);
  }
  void store(const source_position *marks) const noexcept {
    marks_.store(marks, std::memory_order_release);
  }
  const source_position *keep(const source_position *marks) const noexcept {
    const source_position *first = nullptr;
    return marks_.compare_exchange_strong(first, marks,
                                          std::memory_order_acq_rel)
               ? marks
               : first;
  }
#else
  mutable const source_position *marks_ = nullptr;

  const source_position *load() const noexcept {
    return __atomic_load_n(&marks_, __ATOMIC_ACQUIRE);
  }
  void store(const source_position *marks) const noexcept {
    __atomic_store_n(&marks_, marks, __ATOMIC_RELEASE);
  }
  /// Keeps these marks if there are none yet. Gives those that are kept.
  const source_position *keep(const source_position *marks) const noexcept {
    const source_position *first = nullptr;
    return __atomic_compare_exchange_n(&marks_, &first, marks, false,
                                       __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)
               ? marks
               : first;
  }
#endif
};

} // namespace ctparsing::detail

#endif
