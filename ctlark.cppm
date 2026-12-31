module;
// `import std` brings no macros, such as those that say what the standard
// library has.
#include <version>

export module ctlark;
import std;

#define CTLARK_IN_A_MODULE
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

#include "ctlark.hpp"
