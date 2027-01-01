// no_function_makes_a_value_of
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: NUMBER NUMBER\n"
                                              "NUMBER: /[0-9]/";

constexpr auto add =
    ctlark::transformer<int>("start", [](int a, int b) { return a + b; });
constexpr int sum = add.transform(ctlark::lark<grammar>::parse("12"));
