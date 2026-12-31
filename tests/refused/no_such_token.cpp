// ctlark: lexical error
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"\n";
static constexpr ctll::fixed_string text = "b";

constexpr auto tree = ctlark::parse<grammar, text>();
