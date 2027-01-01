// the_start_rule_is_not_defined
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"\n";

constexpr auto tree = ctlark::lark<grammar>::parse("a", "begin");
