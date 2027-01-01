// parse_failed(_at)?<.*1, ?3>
#define CTPARSING_VERBOSE_ERRORS
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"+\n";
static constexpr ctll::fixed_string text = "aab";

constexpr auto tree = ctparsing::parse<grammar, text>();
