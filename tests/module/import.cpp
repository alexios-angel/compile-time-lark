// A program that has ctlark from the module, and includes nothing.
import std;
import ctlark;

static constexpr ctll::fixed_string grammar = "start: WORD+\n"
                                              "WORD: /[a-z]+/\n"
                                              "%ignore \" \"\n";

int main() {
  constexpr auto tree = ctlark::parse<grammar, "from a module">();
  return tree.child_count() == 3 ? 0 : 1;
}
