// the_text_ends_too_early
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: \"a\" \"a\"\n";

constexpr auto tree = ctparsing::lark<grammar>::parse("a");
