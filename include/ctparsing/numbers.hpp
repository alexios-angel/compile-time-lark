#ifndef CTPARSING__NUMBERS__HPP
#define CTPARSING__NUMBERS__HPP

#include "../ctll/utilities.hpp"
#include "error.hpp"
#ifndef CTPARSING_IN_A_MODULE
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <type_traits>
#endif

// Numbers out of texts, as int(text) and float(text) in Python:
//
//   static_assert(ctparsing::to<double>("-1.5e3") == -1500);
//
// The standard library can't do that in a constant, and before GCC 11 and
// LLVM 20 it couldn't read a double at all. Here each result is the double that
// is nearest to what the text says, no matter how many digits there are.

namespace ctparsing {

namespace detail {

/// Says what is wrong with a text. No constant can come out of this.
[[noreturn]] inline void fail_with(std::string_view before,
                                   std::string_view text,
                                   std::string_view after) {
  keep_sink out{};
  out.put(before);
  out.put(text);
  out.put(after);
  fail(lark_error{out.view()});
}
[[noreturn]] inline void this_text_is_not_a_number(std::string_view text) {
  fail_with("ctparsing: '", text, "' is not a number");
}
[[noreturn]] inline void this_number_does_not_fit(std::string_view text) {
  fail_with("ctparsing: ", text, " does not fit into the type of the number");
}

constexpr bool is_decimal_digit(char c) noexcept {
  return c >= '0' && c <= '9';
}

/// Takes the digits at the begin of a text away.
constexpr std::string_view take_digits(std::string_view &text) noexcept {
  std::size_t count = 0;
  while (count < text.size() && is_decimal_digit(text[count])) {
    ++count;
  }
  const std::string_view digits = text.substr(0, count);
  text.remove_prefix(count);
  return digits;
}
/// Takes a + or a - away, and says whether it was a minus.
constexpr bool take_sign(std::string_view &text) noexcept {
  const bool is_negative = !text.empty() && text.front() == '-';
  if (is_negative || (!text.empty() && text.front() == '+')) {
    text.remove_prefix(1);
  }
  return is_negative;
}

/// How far a whole number can go to one side of 0.
template <typename T>
constexpr std::uint64_t farthest(bool is_negative) noexcept {
  constexpr auto most =
      static_cast<std::uint64_t>(std::numeric_limits<T>::max());
  if (is_negative) {
    return std::is_signed_v<T> ? most + 1 : 0;
  }
  return most;
}

/// Reads a whole number.
template <typename T> constexpr T read_whole(std::string_view text) {
  std::string_view rest = text;
  const bool is_negative = take_sign(rest);
  const std::string_view digits = take_digits(rest);
  if (digits.empty() || !rest.empty()) {
    this_text_is_not_a_number(text);
  }
  const std::uint64_t most = farthest<T>(is_negative);
  std::uint64_t value = 0;
  for (const char c : digits) {
    const auto digit = static_cast<std::uint64_t>(c - '0');
    if (digit > most || value > (most - digit) / 10) {
      this_number_does_not_fit(text);
    }
    value = (value * 10) + digit;
  }
  using bits = std::make_unsigned_t<T>;
  return static_cast<T>(static_cast<bits>(is_negative ? 0 - value : value));
}

/// A whole number of more than 4,000 bits. So many take the longest numbers
/// that lie near the middle between two doubles.
struct big_number {
  std::uint32_t parts[130]{}; ///< the lowest comes first
  int count = 0;              ///< of them, without zeros at the top

  constexpr void multiply(std::uint32_t factor, std::uint32_t more) noexcept {
    std::uint64_t carry = more;
    for (int i = 0; i < count; ++i) {
      carry += std::uint64_t{parts[i]} * factor;
      parts[i] = static_cast<std::uint32_t>(carry);
      carry >>= 32;
    }
    if (carry != 0) {
      parts[count++] = static_cast<std::uint32_t>(carry);
    }
  }
  /// Multiplies with a power of 10.
  constexpr void add_places(std::int64_t places) noexcept {
    for (; places >= 9; places -= 9) {
      multiply(1000000000, 0);
    }
    for (; places > 0; --places) {
      multiply(10, 0);
    }
  }
  /// Multiplies with a power of 2.
  constexpr void add_bits(int bits) noexcept {
    for (; bits >= 31; bits -= 31) {
      multiply(std::uint32_t{1} << 31, 0);
    }
    multiply(std::uint32_t{1} << bits, 0);
  }
  constexpr void halve() noexcept {
    for (int i = 0; i < count; ++i) {
      const std::uint32_t above = i + 1 < count ? parts[i + 1] : 0;
      parts[i] = (parts[i] >> 1) | (above << 31);
    }
    count -= count > 0 && parts[count - 1] == 0 ? 1 : 0;
  }
  constexpr int bits() const noexcept {
    int bits = 32 * count;
    for (std::uint32_t top = count > 0 ? parts[count - 1] : 0;
         top != 0 && top >> 31 == 0; top <<= 1) {
      --bits;
    }
    return bits;
  }
  constexpr bool is_less_than(const big_number &other) const noexcept {
    int at = count - 1;
    if (count != other.count || count == 0) {
      return count < other.count;
    }
    while (at > 0 && parts[at] == other.parts[at]) {
      --at;
    }
    return parts[at] < other.parts[at];
  }
  /// Takes another number away if it isn't larger, and says whether it did.
  constexpr bool take(const big_number &other) noexcept {
    if (is_less_than(other)) {
      return false;
    }
    std::int64_t carry = 0;
    for (int i = 0; i < count; ++i) {
      carry += std::int64_t{parts[i]} - (i < other.count ? other.parts[i] : 0);
      parts[i] = static_cast<std::uint32_t>(carry);
      carry >>= 32;
    }
    while (count > 0 && parts[count - 1] == 0) {
      --count;
    }
    return true;
  }
};

/// What a text such as -12.5e3 says: digits times a power of 10.
struct decimal {
  std::string_view whole;    ///< the digits before the point
  std::string_view fraction; ///< and those behind it
  std::int64_t exponent = 0;
  bool is_negative = false;
  bool is_number = false;
  // The first and the last digit that isn't a zero, and how many there are.
  std::size_t first = 0;
  std::size_t last = 0;
  std::size_t count = 0;

  constexpr explicit decimal(std::string_view text) noexcept
      : is_negative(take_sign(text)) {
    whole = take_digits(text);
    if (!text.empty() && text.front() == '.') {
      text.remove_prefix(1);
      fraction = take_digits(text);
    }
    is_number = !whole.empty() || !fraction.empty();
    if (!text.empty() && (text.front() == 'e' || text.front() == 'E')) {
      text.remove_prefix(1);
      read_exponent(text);
    }
    is_number = is_number && text.empty();
    find_ends();
  }

  constexpr std::uint32_t digit(std::size_t i) const noexcept {
    const char c = i < whole.size() ? whole[i] : fraction[i - whole.size()];
    return static_cast<std::uint32_t>(c - '0');
  }
  /// By what power of 10 the last digit counts.
  constexpr std::int64_t places() const noexcept {
    return exponent + static_cast<std::int64_t>(whole.size()) - 1 -
           static_cast<std::int64_t>(last);
  }

private:
  constexpr void read_exponent(std::string_view &text) noexcept {
    const bool is_below_zero = take_sign(text);
    const std::string_view digits = take_digits(text);
    is_number = is_number && !digits.empty();
    for (const char c : digits) { // no text is so long that more would matter
      exponent =
          exponent < 1000000000000000 ? (exponent * 10) + (c - '0') : exponent;
    }
    exponent = is_below_zero ? -exponent : exponent;
  }
  constexpr void find_ends() noexcept {
    for (std::size_t i = 0; i < whole.size() + fraction.size(); ++i) {
      if (digit(i) != 0) {
        first = count == 0 ? i : first;
        last = i;
        count = last - first + 1;
      }
    }
  }
};

/// A number in bits, of which the last one counts a power of 2.
struct binary {
  std::uint64_t bits = 0;
  int power = 0;
  bool is_more = false; ///< and something behind the last bit
};

/// Divides, and gives one or two bits more than a number with so many digits
/// has. Neither part is 0.
constexpr binary divide(big_number above, big_number below, int digits,
                        int lowest_power) noexcept {
  binary result{};
  result.power = above.bits() - below.bits() - digits - 1;
  if (result.power < lowest_power) {
    result.power = lowest_power;
  }
  above.add_bits(result.power < 0 ? -result.power : 0);
  below.add_bits((result.power > 0 ? result.power : 0) + digits + 1);
  for (int i = 0; i < digits + 2; ++i) {
    result.bits = (result.bits * 2) + (above.take(below) ? 1 : 0);
    below.halve();
  }
  result.is_more = above.count != 0;
  return result;
}

/// Takes bits away until no more than a number with so many digits has are
/// left. It rounds to the nearest one, and to the even one of two.
constexpr void round_off(binary &number, int digits,
                         int lowest_power) noexcept {
  bool is_half = false; // the last bit that went away
  while (number.bits >> digits != 0 || number.power < lowest_power) {
    number.is_more = number.is_more || is_half;
    is_half = (number.bits & 1) != 0;
    number.bits >>= 1;
    ++number.power;
  }
  if (is_half && (number.is_more || (number.bits & 1) != 0)) {
    ++number.bits;
  }
}

/// The number of type T that is nearest to a fraction. Neither part is 0.
template <typename T>
constexpr T nearest(const big_number &above, const big_number &below) noexcept {
  using limits = std::numeric_limits<T>;
  constexpr int lowest = limits::min_exponent - limits::digits;
  binary number = divide(above, below, limits::digits, lowest - 1);
  round_off(number, limits::digits, lowest);
  // GCC stops at a number that runs over in a constant.
  const int room = limits::max_exponent - number.power;
  if (room < 64 && number.bits >> room != 0) {
    return limits::infinity();
  }
  T result = static_cast<T>(number.bits);
  for (; number.power > 0; --number.power) {
    result *= 2;
  }
  for (; number.power < 0; ++number.power) {
    result /= 2;
  }
  return result;
}

/// The number that a decimal says, if one multiplication or division gives it.
/// That is so if both of its parts fit into the type. Otherwise it is negative.
template <typename T> constexpr T read_short(const decimal &number) noexcept {
  const std::int64_t places = number.places();
  const std::int64_t size = places < 0 ? -places : places;
  constexpr std::int64_t most = std::numeric_limits<T>::digits * 3 / 7;
  // A processor that keeps more bits than a double has would round twice.
  constexpr bool is_plain = FLT_EVAL_METHOD == 0 || FLT_EVAL_METHOD == 1;
  if (!is_plain || number.count > 18 || size > most) {
    return -1;
  }
  std::uint64_t digits = 0;
  for (std::size_t i = number.first; i <= number.last; ++i) {
    digits = (digits * 10) + number.digit(i);
  }
  if (digits >> std::numeric_limits<T>::digits != 0) {
    return -1;
  }
  T power = 1;
  for (std::int64_t i = 0; i < size; ++i) {
    power *= 10;
  }
  return places < 0 ? static_cast<T>(digits) / power
                    : static_cast<T>(digits) * power;
}

/// The number that a decimal says, whatever it takes.
template <typename T> constexpr T read_long(const decimal &number) noexcept {
  using limits = std::numeric_limits<T>;
  std::int64_t places = number.places();
  const std::int64_t size = places + static_cast<std::int64_t>(number.count);
  if (size > limits::max_exponent10 + 1) {
    return limits::infinity();
  }
  if (size < limits::min_exponent10 - limits::digits10 - 2) {
    return 0;
  }
  // No middle between two doubles has more than 768 digits. So of what comes
  // behind 770 only matters that it is there.
  constexpr std::size_t enough = 770;
  const std::size_t kept = number.count < enough ? number.count : enough;
  big_number above{};
  for (std::size_t i = 0; i < kept; ++i) {
    above.multiply(10, number.digit(number.first + i));
  }
  if (kept < number.count) {
    above.multiply(10, 1);
    places += static_cast<std::int64_t>(number.count - kept) - 1;
  }
  big_number below{};
  below.multiply(0, 1);
  above.add_places(places);
  below.add_places(-places);
  return nearest<T>(above, below);
}

/// Reads a number that can have a point and an exponent.
template <typename T> constexpr T read_fraction(std::string_view text) {
  static_assert(std::numeric_limits<T>::digits <= DBL_MANT_DIG,
                "ctparsing: only a float or a double can be read");
  const decimal number{text};
  if (!number.is_number) {
    this_text_is_not_a_number(text);
  }
  T size = 0;
  if (number.count != 0) {
    size = read_short<T>(number);
    size = size < 0 ? read_long<T>(number) : size;
  }
  return number.is_negative ? -size : size;
}

/// What to<T> is.
template <typename T> struct reader_of {
  static_assert(!std::is_same_v<T, bool>,
                "ctparsing: what text is true? Write a function of your own");

  constexpr T operator()(std::string_view text) const {
    if constexpr (std::is_integral_v<T>) {
      return read_whole<T>(text);
    } else if constexpr (std::is_floating_point_v<T>) {
      return read_fraction<T>(text);
    } else {
      return T(text);
    }
  }
};

} // namespace detail

/// Makes a number of a text or a token. Throws a lark_error if it is none, or
/// if it doesn't fit. All other types are made of the text as they are:
/// `ctparsing::to<std::string>`.
CTLL_EXPORT template <typename T> inline constexpr detail::reader_of<T> to{};

} // namespace ctparsing

#endif
