// ctparsing: the grammar is not usable
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: missing\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctparsing::parse<grammar, text>();
