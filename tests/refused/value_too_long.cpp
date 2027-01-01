// ctlark: this literal is too long
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"*\n";

#define A16 "aaaaaaaaaaaaaaaa"
#define A128 A16 A16 A16 A16 A16 A16 A16 A16
#define A1024 A128 A128 A128 A128 A128 A128 A128 A128
constexpr auto tree = ctlark::lark<grammar>::parse(A1024);
