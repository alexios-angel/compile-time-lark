// The C++17 face of the API: inputs, grammars and keys are constexpr
// ctll::fixed_string VARIABLES (which have linkage) instead of string
// literals. Compilation is the test.
#include "check.hpp"

#include <ctparsing.hpp>
#include <gtest/gtest.h>

static constexpr auto hello_grammar =
    ctll::fixed_string{"start: WORD \",\" WORD \"!\"\n"
                       "WORD: /\\w+/\n"
                       "%ignore \" \"\n"};
static constexpr auto hello_input = ctll::fixed_string{"Hello, World!"};

constexpr auto hello = ctparsing::parse<hello_grammar, hello_input>();
CHECK(hello.repr() ==
      std::string_view{
          "Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])"});
CHECK(hello.data() == std::string_view{"start"});
CHECK(hello.child_count() == 2);
CHECK(hello.child<0>().value() == std::string_view{"Hello"});
CHECK(hello.pretty() == std::string_view{"start\n  Hello\n  World\n"});

CHECK(ctparsing::grammar_valid<hello_grammar>);
CHECK(ctparsing::is_valid<hello_grammar, hello_input>);
static constexpr auto bad_input = ctll::fixed_string{"nope"};
CHECK(!ctparsing::is_valid<hello_grammar, bad_input>);

// get<> with a named key, alternate start
static constexpr auto multi = ctll::fixed_string{"start: pair+\n"
                                                 "pair: NAME \"=\" NAME\n"
                                                 "other: NAME\n"
                                                 "NAME: /[a-z]+/\n"
                                                 "%ignore \" \"\n"};
static constexpr auto multi_input = ctll::fixed_string{"a=b c=d"};
constexpr auto doc = ctparsing::parse<multi, multi_input>();
static constexpr ctll::fixed_string pair_key = "pair";
CHECK(doc.template count<pair_key>() == 2);
CHECK(doc.template get<pair_key>().child<0>().value() == std::string_view{"a"});

static constexpr auto other_start = ctll::fixed_string{"other"};
static constexpr auto other_input = ctll::fixed_string{"zz"};
constexpr auto o = ctparsing::parse<multi, other_input, other_start>();
CHECK(o.data() == std::string_view{"other"});

// the parser as an object
constexpr ctparsing::lark<hello_grammar> parser;
CHECK(parser.valid &&parser.error().empty());
CHECK(parser.parse<hello_input>().repr() == hello.repr());
CHECK(parser.matches<hello_input> && !parser.matches<bad_input>);
constexpr ctparsing::lark<multi, other_start> other_parser;
CHECK(other_parser.parse<other_input>().data() == "other");
CHECK(other_parser.parse<multi_input, ctparsing::default_start_rule>().data() ==
      "start");

// diagnostics through the variable-form API
CHECK(ctparsing::error_info<hello_grammar, hello_input>().ok());
CHECK(ctparsing::error_message<hello_grammar, hello_input>() ==
      std::string_view{});
static constexpr auto lex_input = ctll::fixed_string{"Hello, W0rld?"};
constexpr auto lex_err = ctparsing::error_info<hello_grammar, lex_input>();
CHECK(lex_err.kind == ctparsing::error_kind::lex);
CHECK(lex_err.position == 12 && lex_err.line == 1 && lex_err.column == 13);

// A column is a character, however many bytes that has, and the caret is below
// the right one.
static constexpr ctll::fixed_string accents =
    "start: /\\w+/ \",\"\n%ignore \" \"";
static constexpr ctll::fixed_string crepes = " cr\303\252pes?";
constexpr auto crepes_err = ctparsing::error_info<accents, crepes>();
CHECK(crepes_err.position == 8 && crepes_err.column == 8);
CHECK(ctparsing::error_message<accents, crepes>() ==
      std::string_view{
          "ctparsing: lexical error at line 1, column 8: no expected "
          "terminal matches\n"
          "   cr\303\252pes?\n"
          "         ^\n"
          "expected: ','"});
// A long line is cut between two characters.
static constexpr ctll::fixed_string long_line =
    "\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251"
    "\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251"
    "\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251"
    "\303\251\303\251\303\251\303\251\303\251\303\251\303\251\303\251a?";
constexpr auto cut = ctparsing::error_message<accents, long_line>();
CHECK(cut.find("\n  \303\251") == 75 && cut.find("^") - cut.find("?") == 34);
CHECK(lex_err.expected_count == 1 &&
      lex_err.expected[0] == std::string_view{"!"});
CHECK(ctparsing::error_message<hello_grammar, lex_input>() ==
      std::string_view{"ctparsing: lexical error at line 1, column 13: no "
                       "expected terminal matches\n"
                       "  Hello, W0rld?\n"
                       "              ^\n"
                       "expected: '!'"});
static constexpr auto bad_grammar_text_g = ctll::fixed_string{"start: \"a\n"};
CHECK(ctparsing::grammar_error_info<bad_grammar_text_g>().kind ==
      ctparsing::error_kind::bad_grammar_text);
CHECK(ctparsing::grammar_error_info<hello_grammar>().ok());

// the debugging toolbox through the variable-form API
constexpr auto traced =
    ctparsing::debug::traced_parse<hello_grammar, lex_input>();
CHECK(!traced.ok);
CHECK(traced.error.kind == ctparsing::error_kind::lex);
CHECK(traced.log.events > 0);
CHECK(ctparsing::debug::dump_tokens<hello_grammar, hello_input>() ==
      std::string_view{"WORD 'Hello' @0..5\n"
                       "COMMA ',' @5..6\n"
                       "WORD 'World' @7..12\n"
                       "BANG '!' @12..13\n"});
CHECK(ctparsing::debug::dump_grammar<hello_grammar>() ==
      std::string_view{"terminal WORD\n"
                       "terminal __IGNORE_0 ' ' %ignore\n"
                       "terminal COMMA ','\n"
                       "terminal BANG '!'\n"
                       "start: WORD COMMA WORD BANG\n"});

TEST(cxx17, parses_a_text_at_run_time) {
  const auto parsed =
      ctparsing::debug::parse_runtime<hello_grammar>("Ahoy, Sailor!");
  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.tokens.size(), 4u);
}
