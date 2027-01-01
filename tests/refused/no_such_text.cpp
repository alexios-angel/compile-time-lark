// ctparsing: syntax error
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\" \"a\"\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctparsing::parse<grammar, text>();
