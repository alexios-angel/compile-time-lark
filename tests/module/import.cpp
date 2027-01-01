// A program that has ctparsing from the module, and includes nothing.
import std;
import ctparsing;

static constexpr ctll::fixed_string grammar = "start: WORD+\n"
                                              "WORD: /[a-z]+/\n"
                                              "%ignore \" \"\n";

int main() {
  constexpr auto tree = ctparsing::parse<grammar, "from a module">();
  return tree.child_count() == 3 ? 0 : 1;
}
