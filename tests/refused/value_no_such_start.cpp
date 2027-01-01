// the_start_rule_is_not_defined
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"\n";

constexpr auto tree = ctparsing::lark<grammar>::parse("a", "begin");
