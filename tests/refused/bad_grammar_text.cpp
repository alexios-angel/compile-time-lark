// ctparsing: the grammar text is not valid Lark
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: (\"a\"\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctparsing::parse<grammar, text>();
