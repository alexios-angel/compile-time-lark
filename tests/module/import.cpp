// A program that has ctparsing from the module, and includes nothing.
import std;
import ctparsing;

static constexpr ctll::fixed_string words = "start: WORD+\n"
                                            "WORD: /[a-z]+/\n"
                                            "%ignore \" \"\n";
static_assert(ctparsing::parse<words, "from a module">().child_count() == 3);

static constexpr ctll::fixed_string sums = "?start: NUMBER\n"
                                           "      | start \"+\" NUMBER -> add\n"
                                           "%import common.NUMBER\n"
                                           "%ignore \" \"\n";
constexpr ctparsing::lark<sums> parser;
constexpr auto add_up = ctparsing::transformer<double>(
    "add", [](double a, double b) { return a + b; }, "NUMBER",
    ctparsing::to<double>);
static_assert(add_up.transform(parser.parse("1 + 2 + 0.5")) == 3.5);

int main() {
  const std::string text = "1 + 2 + 0.5";
  const ctparsing::parse_tree tree = parser.parse(text);
  if (add_up.transform(tree) != 3.5 || tree.children()[-1] != "0.5" ||
      parser.try_parse(text + " +")) {
    return 1;
  }
  try {
    parser.parse(text + " +");
  } catch (const ctparsing::unexpected_eof &error) {
    return error.line() == 1 ? 0 : 2;
  }
  return 3;
}
