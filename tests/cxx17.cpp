// The C++17 face of the API: inputs, grammars and keys are constexpr
// ctll::fixed_string VARIABLES (which have linkage) instead of string
// literals. Compilation is the test.
#include <ctlark.hpp>

static constexpr auto hello_grammar =
    ctll::fixed_string{"start: WORD \",\" WORD \"!\"\n"
                       "WORD: /\\w+/\n"
                       "%ignore \" \"\n"};
static constexpr auto hello_input = ctll::fixed_string{"Hello, World!"};

constexpr auto hello = ctlark::parse<hello_grammar, hello_input>();
static_assert(hello.repr() ==
              std::string_view{
                  "Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])"});
static_assert(hello.data() == std::string_view{"start"});
static_assert(hello.child_count() == 2);
static_assert(hello.child<0>().value() == std::string_view{"Hello"});
static_assert(hello.pretty() == std::string_view{"start\n  Hello\n  World\n"});

static_assert(ctlark::grammar_valid<hello_grammar>);
static_assert(ctlark::is_valid<hello_grammar, hello_input>);
static constexpr auto bad_input = ctll::fixed_string{"nope"};
static_assert(!ctlark::is_valid<hello_grammar, bad_input>);

// get<> with a named key, alternate start
static constexpr auto multi = ctll::fixed_string{"start: pair+\n"
                                                 "pair: NAME \"=\" NAME\n"
                                                 "other: NAME\n"
                                                 "NAME: /[a-z]+/\n"
                                                 "%ignore \" \"\n"};
static constexpr auto multi_input = ctll::fixed_string{"a=b c=d"};
constexpr auto doc = ctlark::parse<multi, multi_input>();
static constexpr ctll::fixed_string pair_key = "pair";
static_assert(doc.template count<pair_key>() == 2);
static_assert(doc.template get<pair_key>().child<0>().value() ==
              std::string_view{"a"});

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

// diagnostics through the variable-form API
static_assert(ctlark::error_info<hello_grammar, hello_input>().ok());
static_assert(ctlark::error_message<hello_grammar, hello_input>() ==
              std::string_view{});
static constexpr auto lex_input = ctll::fixed_string{"Hello, W0rld?"};
constexpr auto lex_err = ctlark::error_info<hello_grammar, lex_input>();
static_assert(lex_err.kind == ctlark::error_kind::lex);
static_assert(lex_err.position == 12 && lex_err.line == 1 &&
              lex_err.column == 13);
static_assert(lex_err.expected_count == 1 &&
              lex_err.expected[0] == std::string_view{"!"});
static_assert(ctlark::error_message<hello_grammar, lex_input>() ==
              std::string_view{"ctlark: lexical error at line 1, column 13: no "
                               "expected terminal matches\n"
                               "  Hello, W0rld?\n"
                               "              ^\n"
                               "expected: '!'"});
static constexpr auto bad_grammar_text_g = ctll::fixed_string{"start: \"a\n"};
static_assert(ctlark::grammar_error_info<bad_grammar_text_g>().kind ==
              ctlark::error_kind::bad_grammar_text);
static_assert(ctlark::grammar_error_info<hello_grammar>().ok());

// the debugging toolbox through the variable-form API
constexpr auto traced = ctlark::debug::traced_parse<hello_grammar, lex_input>();
static_assert(!traced.ok);
static_assert(traced.error.kind == ctlark::error_kind::lex);
static_assert(traced.log.events > 0);
static_assert(ctlark::debug::dump_tokens<hello_grammar, hello_input>() ==
              std::string_view{"WORD 'Hello' @0..5\n"
                               "COMMA ',' @5..6\n"
                               "WORD 'World' @7..12\n"
                               "BANG '!' @12..13\n"});
static_assert(ctlark::debug::dump_grammar<hello_grammar>() ==
              std::string_view{"terminal WORD\n"
                               "terminal __anon_0 ' ' %ignore\n"
                               "terminal COMMA ','\n"
                               "terminal BANG '!'\n"
                               "start: WORD COMMA WORD BANG\n"});

int main() {
  const auto rt = ctlark::debug::parse_runtime<hello_grammar>("Ahoy, Sailor!");
  return rt.ok && rt.tokens.size() == 4 ? 0 : 1;
}
