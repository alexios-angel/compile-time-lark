// The C++17 face of the API: inputs, grammars and keys are constexpr
// ctll::fixed_string VARIABLES (which have linkage) instead of string
// literals. Compilation is the test.
#include <ctlark.hpp>

static constexpr auto hello_grammar = ctll::fixed_string{
"start: WORD \",\" WORD \"!\"\n"
"WORD: /\\w+/\n"
"%ignore \" \"\n"};
static constexpr auto hello_input = ctll::fixed_string{"Hello, World!"};

constexpr auto hello = ctlark::parse<hello_grammar, hello_input>();
static_assert(hello.repr() == std::string_view{"Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])"});
static_assert(hello.data() == std::string_view{"start"});
static_assert(hello.child_count() == 2);
static_assert(hello.child<0>().value() == std::string_view{"Hello"});
static_assert(hello.pretty() == std::string_view{"start\n  Hello\n  World\n"});

static_assert(ctlark::grammar_valid<hello_grammar>);
static_assert(ctlark::is_valid<hello_grammar, hello_input>);
static constexpr auto bad_input = ctll::fixed_string{"nope"};
static_assert(!ctlark::is_valid<hello_grammar, bad_input>);

// get<> with a named key, alternate start
static constexpr auto multi = ctll::fixed_string{
"start: pair+\n"
"pair: NAME \"=\" NAME\n"
"other: NAME\n"
"NAME: /[a-z]+/\n"
"%ignore \" \"\n"};
static constexpr auto multi_input = ctll::fixed_string{"a=b c=d"};
constexpr auto doc = ctlark::parse<multi, multi_input>();
static constexpr ctll::fixed_string pair_key = "pair";
static_assert(doc.template count<pair_key>() == 2);
static_assert(doc.template get<pair_key>().child<0>().value() == std::string_view{"a"});

static constexpr auto other_start = ctll::fixed_string{"other"};
static constexpr auto other_input = ctll::fixed_string{"zz"};
constexpr auto o = ctlark::parse<multi, other_input, other_start>();
static_assert(o.data() == std::string_view{"other"});

// the lark<> spelling
using hp = ctlark::lark<hello_grammar>;
static_assert(hp::valid);
constexpr auto hello2 = hp::parse<hello_input>();
static_assert(std::is_same_v<decltype(hello), decltype(hello2)>);
static_assert(hp::matches<hello_input>);

int main() { return 0; }
