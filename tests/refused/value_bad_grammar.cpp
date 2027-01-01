// ctlark: this grammar can't be used
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: missing\n";

constexpr ctlark::lark<grammar> parser;
