// Numbers out of texts: to<T> has to give the nearest one, while compiling as
// well as in a program that runs.
#include "check.hpp"

#include <ctparsing.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <gmock/gmock.h>
#include <limits>
#include <random>
#include <string>

namespace {

using ctparsing::to;
constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr float float_infinity = std::numeric_limits<float>::infinity();

CHECK(to<int>("42") == 42 && to<int>("-7") == -7 && to<int>("+7") == 7);
CHECK(to<int>("000") == 0 && to<int>("-0") == 0 && to<unsigned>("-0") == 0);
CHECK(to<std::int8_t>("-128") == -128 && to<std::uint8_t>("255") == 255);
CHECK(to<std::int64_t>("9223372036854775807") == 9223372036854775807);
CHECK(to<std::int64_t>("-9223372036854775808") == -9223372036854775807 - 1);
CHECK(to<std::uint64_t>("18446744073709551615") == 18446744073709551615U);

CHECK(to<double>("0") == 0 && to<double>("1.5") == 1.5);
CHECK(to<double>("-1.5e3") == -1500 && to<double>("+2E-1") == 0.2);
CHECK(to<double>("5.") == 5 && to<double>(".5") == 0.5);
CHECK(to<double>("0.1") == 0.1 && to<float>("0.1") == 0.1F);
CHECK(to<double>("0.30000000000000004") == 0.30000000000000004);
CHECK(to<double>("123456789012345678901234567890") ==
      123456789012345678901234567890.0);
CHECK(to<double>("1e22") == 1e22 && to<double>("1e23") == 1e23);
CHECK(to<double>("0.00000000000000000000000000000000000000001e41") == 1);
CHECK(to<double>("0e999999999999999999999") == 0);

// between two numbers: the even one, or the nearer one
CHECK(to<double>("9007199254740993") == 9007199254740992);
CHECK(to<double>("9007199254740995") == 9007199254740996);
CHECK(to<double>("9007199254740993.000000000000000000000000000001") ==
      9007199254740994);
CHECK(to<double>("9007199254740992.999999999999999999999999999999") ==
      9007199254740992);
CHECK(to<float>("16777217") == 16777216 && to<float>("16777219") == 16777220);

// the largest and the smallest numbers
CHECK(to<double>("1.7976931348623157e308") == 1.7976931348623157e308);
CHECK(to<double>("1.7976931348623158e308") == 1.7976931348623157e308);
CHECK(to<double>("1.7976931348623159e308") == infinity);
CHECK(to<double>("-1e309") == -infinity && to<double>("1e99999") == infinity);
CHECK(to<double>("2.2250738585072014e-308") == 2.2250738585072014e-308);
CHECK(to<double>("2.2250738585072011e-308") == 2.2250738585072011e-308);
CHECK(to<double>("4.9e-324") == 4.9e-324);
CHECK(to<double>("2.4703282292062328e-324") == 4.9e-324);
CHECK(to<double>("2.4703282292062327e-324") == 0);
CHECK(to<double>("1e-999999") == 0);
CHECK(to<float>("3.4028235e38") == 3.4028235e38F);
CHECK(to<float>("3.4028236e38") == float_infinity);
CHECK(to<float>("1.4e-45") == 1.4e-45F);
CHECK(to<float>("7.006492321624086e-46") == 1.4e-45F);
CHECK(to<float>("7.006492321624085e-46") == 0);

TEST(Numbers, KeepTheSignOfZero) {
  EXPECT_TRUE(std::signbit(to<double>("-0.0")));
  EXPECT_TRUE(std::signbit(to<float>("-1e-99")));
  EXPECT_FALSE(std::signbit(to<double>("0")));
}

/// Whether the C library reads the same number.
void compare(const std::string &text) {
  EXPECT_EQ(to<double>(text), std::strtod(text.c_str(), nullptr)) << text;
  EXPECT_EQ(to<float>(text), std::strtof(text.c_str(), nullptr)) << text;
}

TEST(Numbers, AreThoseOfTheCLibrary) {
  std::mt19937_64 random(1);
  const auto below = [&random](std::uint64_t end) { return random() % end; };
  for (int i = 0; i < 20000; ++i) {
    std::string digits;
    for (std::uint64_t left = below(40) + 1; left > 0; --left) {
      digits += static_cast<char>('0' + below(10));
    }
    std::string text = digits;
    text.insert(below(text.size() + 1), ".");
    compare(text);
    compare(text + "e" + std::to_string(static_cast<int>(below(700)) - 360));
    compare(digits + "e-" + std::to_string(digits.size() + below(60)));
  }
}

TEST(Numbers, AreRightInTheMiddleOfTwo) {
  std::mt19937_64 random(2);
  constexpr std::uint64_t first = std::uint64_t{1} << 53;
  for (int i = 0; i < 5000; ++i) {
    // An odd number of 54 bits lies between two doubles. The C library isn't
    // asked, because that of Visual Studio stops after 768 digits.
    const std::uint64_t odd = (first + random() % first) | 1;
    const std::uint64_t shift = random() % 10;
    const auto below = static_cast<double>((odd - 1) << shift);
    const auto above = static_cast<double>((odd + 1) << shift);
    const std::string middle = std::to_string(odd << shift);
    EXPECT_EQ(to<double>(middle), (odd & 2) == 0 ? below : above) << middle;
    const std::string more = "." + std::string(random() % 900, '0') + "1";
    EXPECT_EQ(to<double>(middle + more), above) << middle << more;
    const std::string less = std::to_string((odd << shift) - 1) + "." +
                             std::string(1 + random() % 900, '9');
    EXPECT_EQ(to<double>(less), below) << less;
  }
}

/// The digits of a number times 5 to the power of 1075. With e-1075 behind them
/// they say what the number times 2 to the power of -1075 is.
std::string digits_of(std::uint64_t number) {
  std::string digits = std::to_string(number);
  for (int i = 0; i < 1075; ++i) {
    int carry = 0;
    for (auto digit = digits.rbegin(); digit != digits.rend(); ++digit) {
      carry += (*digit - '0') * 5;
      *digit = static_cast<char>('0' + carry % 10);
      carry /= 10;
    }
    digits = (carry > 0 ? std::to_string(carry) : "") + digits;
  }
  return digits;
}

TEST(Numbers, CountEveryDigit) {
  // No middle between two doubles has more digits than this one.
  const std::string middle = digits_of(18014398509481981);
  EXPECT_EQ(middle.size(), 768U);
  const double below = std::ldexp(9007199254740990.0, -1074);
  const double above = std::ldexp(9007199254740991.0, -1074);
  EXPECT_EQ(to<double>(middle + "e-1075"), below);
  EXPECT_EQ(to<double>(middle + std::string(100, '0') + "1e-1176"), above);
  EXPECT_EQ(to<double>(middle.substr(0, 767) + "e-1074"), below);
}

TEST(Numbers, ReadWhatOtherProgramsWrite) {
  std::mt19937_64 random(3);
  for (int i = 0; i < 20000; ++i) {
    const double exponent = static_cast<double>(random() % 2000) - 1060;
    double number = static_cast<double>(random() >> 11);
    for (double left = exponent; left > 0 && number < 1e300; --left) {
      number *= 2;
    }
    for (double left = exponent; left < 0; ++left) {
      number /= 2;
    }
    char text[1200];
    std::snprintf(text, sizeof text, "%.17g", number);
    EXPECT_EQ(to<double>(text), number) << text;
    std::snprintf(text, sizeof text, "%.1100g", number); // all of its digits
    EXPECT_EQ(to<double>(text), number) << text;
  }
}

template <typename T> std::string error_of(std::string_view text) {
  try {
    (void)to<T>(text);
  } catch (const ctparsing::lark_error &error) {
    return error.what();
  }
  return "";
}

TEST(Numbers, RefuseAllOtherTexts) {
  for (const char *text :
       {"", "-", "x", "1x", " 1", "1 ", "1e", "1e+", ".", "-.", "e5", "1.2.3",
        "0x1", "inf", "nan", "--1", "1,5"}) {
    const std::string says =
        std::string("ctparsing: '") + text + "' is not a number";
    EXPECT_EQ(error_of<double>(text), says);
    EXPECT_EQ(error_of<int>(text), says);
  }
  EXPECT_EQ(error_of<int>("1.5"), "ctparsing: '1.5' is not a number");
}

TEST(Numbers, RefuseWhatIsTooLarge) {
  EXPECT_EQ(error_of<std::int8_t>("128"),
            "ctparsing: 128 does not fit into the type of the number");
  EXPECT_EQ(error_of<std::int8_t>("-129"),
            "ctparsing: -129 does not fit into the type of the number");
  EXPECT_NE(error_of<std::uint8_t>("256"), "");
  EXPECT_NE(error_of<unsigned>("-1"), "");
  EXPECT_NE(error_of<std::uint64_t>("18446744073709551616"), "");
  EXPECT_NE(error_of<std::int64_t>("9223372036854775808"), "");
  EXPECT_NE(error_of<std::int64_t>("-9223372036854775809"), "");
  EXPECT_NE(error_of<std::uint64_t>("99999999999999999999999"), "");
}

TEST(Numbers, OtherTypesAreMadeOfTheText) {
  EXPECT_EQ(to<std::string>("1.50"), "1.50");
}

} // namespace
