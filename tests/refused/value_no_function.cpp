// no_function_makes_a_value_of
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: NUMBER NUMBER\n"
                                              "NUMBER: /[0-9]/";

constexpr auto add =
    ctparsing::transformer<int>("start", [](int a, int b) { return a + b; });
constexpr int sum = add.transform(ctparsing::lark<grammar>::parse("12"));
