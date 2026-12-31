// ctlark: the grammar text is not valid Lark
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: (\"a\"\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctlark::parse<grammar, text>();
