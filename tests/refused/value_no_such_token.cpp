// no_expected_terminal_matches_here
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"\n";

constexpr auto tree = ctparsing::lark<grammar>::parse("b");
