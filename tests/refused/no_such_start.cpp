// ctparsing: the start rule is not defined
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "begin: \"a\"\n";
static constexpr ctll::fixed_string text = "a";

constexpr auto tree = ctparsing::parse<grammar, text>();
