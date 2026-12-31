// ctlark: the start rule is not defined
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "begin: \"a\"\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctlark::parse<grammar, text>();
