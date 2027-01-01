// the_text_ends_too_early
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\" \"a\"\n";

constexpr auto tree = ctlark::lark<grammar>::parse("a");
