// no_expected_terminal_matches_here
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"\n";

constexpr auto tree = ctlark::lark<grammar>::parse("b");
