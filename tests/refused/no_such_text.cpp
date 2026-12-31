// ctlark: syntax error
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\" \"a\"\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctlark::parse<grammar, text>();
