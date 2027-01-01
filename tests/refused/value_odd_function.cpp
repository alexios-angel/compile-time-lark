// ctlark: this function takes none of what a transformer can give
#include <ctlark.hpp>

static constexpr ctll::fixed_string grammar = "start: /[0-9]/";

constexpr auto add =
    ctlark::transformer<int>("start", [](int *a) { return *a; });
constexpr int sum = add.transform(ctlark::lark<grammar>::parse("1"));
