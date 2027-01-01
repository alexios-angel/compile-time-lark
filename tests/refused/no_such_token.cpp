// ctparsing: lexical error
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\"\n";
static constexpr ctll::fixed_string text = "b";

constexpr auto tree = ctparsing::parse<grammar, text>();
