// an_optional_part_that_is_not_there_has_no_value
#include <ctparsing.hpp>

static constexpr ctll::fixed_string grammar = "start: \"x\" [NUMBER]\n"
                                              "NUMBER: /[0-9]/";
static constexpr ctll::fixed_string text = "x";
constexpr auto tree = ctparsing::lark<grammar>::parse<text>();
constexpr std::string_view number = tree.children()[0].value();
