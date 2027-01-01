// ctparsing: this grammar can't be used
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: missing\n";

constexpr ctparsing::lark<grammar> parser;
