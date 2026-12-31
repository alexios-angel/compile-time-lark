// ctlark: the grammar is not usable
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: missing\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctlark::parse<grammar, text>();
