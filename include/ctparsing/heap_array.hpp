#ifndef CTPARSING__HEAP_ARRAY__HPP
#define CTPARSING__HEAP_ARRAY__HPP

#include "parse_memory.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <cstring>
#endif

// An array on the heap. Unlike a std::vector, it gives its elements no values:
// with millions of nodes, that would take longer than reading some texts.

namespace ctparsing::detail {

template <typename T> class heap_array {
public:
  constexpr heap_array() noexcept = default;
  /// Nobody may read an element before it has got a value.
  CTPARSING_CONSTEXPR_VECTOR explicit heap_array(std::size_t size)
      : all_(new T[size]), size_(size) {}
  CTPARSING_CONSTEXPR_VECTOR heap_array(const T *from, std::size_t size)
      : heap_array(size) {
    copy(from, size);
  }
  CTPARSING_CONSTEXPR_VECTOR heap_array(const heap_array &other)
      : heap_array(other.all_, other.size_) {}
  constexpr heap_array(heap_array &&other) noexcept { swap(other); }
  CTPARSING_CONSTEXPR_VECTOR heap_array &operator=(heap_array other) noexcept {
    swap(other);
    return *this;
  }
  CTPARSING_CONSTEXPR_VECTOR ~heap_array() { delete[] all_; }

  constexpr T *data() noexcept { return all_; }
  constexpr const T *data() const noexcept { return all_; }
  constexpr std::size_t size() const noexcept { return size_; }

  /// Gets another size, and keeps its first elements.
  CTPARSING_CONSTEXPR_VECTOR void resize(std::size_t size, std::size_t kept) {
    heap_array other(size);
    other.copy(all_, kept);
    swap(other);
  }
  /// Keeps only its first elements, and gives memory back if that is much.
  CTPARSING_CONSTEXPR_VECTOR void shorten(std::size_t size) {
    if (size < size_ / 2) {
      resize(size, size);
    }
    size_ = size;
  }

  /// Gives its first elements their values.
  constexpr void copy(const T *from, std::size_t count) noexcept {
    if (!is_constant_evaluated() && count > 0) {
      std::memcpy(all_, from, count * sizeof(T));
      return;
    }
    for (std::size_t i = 0; i < count; ++i) {
      all_[i] = from[i];
    }
  }

private:
  T *all_ = nullptr;
  std::size_t size_ = 0;

  constexpr void swap(heap_array &other) noexcept {
    T *const all = all_;
    const std::size_t size = size_;
    all_ = other.all_;
    size_ = other.size_;
    other.all_ = all;
    other.size_ = size;
  }
};

} // namespace ctparsing::detail

#endif
