// this_text_is_not_a_number
#include <ctparsing.hpp>

constexpr int number = ctparsing::to<int>("12a");
