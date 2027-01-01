module;
// `import std` brings no macros, such as those that say what the standard
// library has, and how long the digits of a double are.
#include <cfloat>
#include <version>

export module ctparsing;
import std;

#define CTPARSING_IN_A_MODULE
#define CTLL_IN_A_MODULE

using std::int16_t;
using std::int32_t;
using std::int64_t;
using std::int8_t;
using std::size_t;
using std::uint16_t;
using std::uint32_t;
using std::uint64_t;
using std::uint8_t;

#include "ctparsing.hpp"
