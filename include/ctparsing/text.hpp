#ifndef CTPARSING__TEXT__HPP
#define CTPARSING__TEXT__HPP

#ifndef CTPARSING_IN_A_MODULE
#include <cstddef>
#include <string_view>
#endif

namespace ctparsing {

namespace detail {

#if defined(_MSC_VER) && _MSC_VER < 1930 && !defined(__clang__)
// Visual Studio 2019 compares two texts by the way in which it stores their
// bytes. A byte above 127 that comes from a cast differs there from the same
// one in a literal. So these come from a literal.
inline constexpr char upper_bytes[] =
    "\200\201\202\203\204\205\206\207\210\211\212\213\214\215\216\217"
    "\220\221\222\223\224\225\226\227\230\231\232\233\234\235\236\237"
    "\240\241\242\243\244\245\246\247\250\251\252\253\254\255\256\257"
    "\260\261\262\263\264\265\266\267\270\271\272\273\274\275\276\277"
    "\300\301\302\303\304\305\306\307\310\311\312\313\314\315\316\317"
    "\320\321\322\323\324\325\326\327\330\331\332\333\334\335\336\337"
    "\340\341\342\343\344\345\346\347\350\351\352\353\354\355\356\357"
    "\360\361\362\363\364\365\366\367\370\371\372\373\374\375\376\377";

constexpr char char_of(int code) noexcept {
  return (code & 0x80) == 0 ? static_cast<char>(code)
                            : upper_bytes[code & 0x7F];
}
#else
constexpr char char_of(int code) noexcept { return static_cast<char>(code); }
#endif

} // namespace detail

// A compile-time string as a type: one non-type template parameter per
// character. Used for names and token values throughout - two texts
// with the same characters are the same TYPE, which is what makes
// name comparisons and tree lookups plain type equality.

template <auto... Chars> struct text {
  // null-terminated so c_str()/data() work as C strings; size() excludes it
  static constexpr char storage[sizeof...(Chars) + 1]{
      detail::char_of(static_cast<int>(Chars))..., '\0'};

  static constexpr const char *c_str() noexcept { return storage; }
  static constexpr std::size_t size() noexcept { return sizeof...(Chars); }
  static constexpr bool empty() noexcept { return sizeof...(Chars) == 0; }
  static constexpr std::string_view view() noexcept {
    return std::string_view{storage, sizeof...(Chars)};
  }
  constexpr operator std::string_view() const noexcept { return view(); }
  template <auto... Rhs>
  constexpr bool operator==(text<Rhs...>) const noexcept {
    return view() == text<Rhs...>::view();
  }
  friend constexpr bool operator==(text, std::string_view rhs) noexcept {
    return view() == rhs;
  }
  friend constexpr bool operator==(std::string_view lhs, text) noexcept {
    return lhs == view();
  }
#if __cplusplus < 202002L
  template <auto... Rhs>
  constexpr bool operator!=(text<Rhs...>) const noexcept {
    return view() != text<Rhs...>::view();
  }
  friend constexpr bool operator!=(text, std::string_view rhs) noexcept {
    return view() != rhs;
  }
  friend constexpr bool operator!=(std::string_view lhs, text) noexcept {
    return lhs != view();
  }
#endif
};

} // namespace ctparsing

#endif
