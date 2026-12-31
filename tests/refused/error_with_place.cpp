// parse_failed(_at)?<.*1, ?3>
#define CTLARK_VERBOSE_ERRORS
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"+\n";
static constexpr ctll::fixed_string text = "aab";

constexpr auto tree = ctlark::parse<grammar, text>();
