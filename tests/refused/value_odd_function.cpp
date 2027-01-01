// ctparsing: this function takes none of what a transformer can give
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: /[0-9]/";

constexpr auto add =
    ctparsing::transformer<int>("start", [](int *a) { return *a; });
constexpr int sum = add.transform(ctparsing::lark<grammar>::parse("1"));
