// The string-literal NTTP spelling used throughout is C++20; under
// C++17 this file compiles to nothing and cxx17.cpp covers the
// variable-form API instead.
#include "check.hpp"

#include <ctparsing.hpp>
#include <gtest/gtest.h>

#if CTLL_CNTTP_COMPILER_CHECK

using namespace std::string_view_literals;

// ---------------------------------------------------------------------------
// hello world - lark's canonical first example, and the repr contract
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string hello_grammar = R"(
start: WORD "," WORD "!"
WORD: /\w+/
%ignore " "
)";

constexpr auto hello = ctparsing::parse<hello_grammar, "Hello, World!">();

CHECK(hello.repr() ==
      "Tree('start', [Token('WORD', 'Hello'), Token('WORD', 'World')])");
CHECK(hello.pretty() == "start\n  Hello\n  World\n");

CHECK(hello.data() == "start");
CHECK(hello.child_count() == 2);
CHECK(!hello.empty());
CHECK(hello.is_tree() && !hello.is_token());
CHECK(decltype(hello)::node_kind == ctparsing::kind::tree);
CHECK(hello.child<0>().is_token());
CHECK(hello.child<0>().type() == "WORD");
CHECK(hello.child<0>().value() == "Hello");
CHECK(hello.child<0>().size() == 5);
CHECK(hello.child<1>().value() == "World");
CHECK(hello.child<0>() == "Hello"sv);
CHECK("World"sv == hello.child<1>());
CHECK(hello.child<0>().repr() == "Token('WORD', 'Hello')");

// the same parse through the Python-flavoured spelling is the same type
using hello_parser = ctparsing::lark<hello_grammar>;
CHECK(hello_parser::valid);
CHECK(hello_parser::error() == "");
constexpr auto hello2 = ctparsing::parse<hello_grammar, "Hello, World!">();
CHECK(std::is_same_v<decltype(hello), decltype(hello2)>);
CHECK(hello_parser::matches<"Ahoy, Sailor!">);
CHECK(!hello_parser::matches<"Hello World!">);

// ---------------------------------------------------------------------------
// validity as a bool, and what it rejects
// ---------------------------------------------------------------------------

CHECK(ctparsing::grammar_valid<hello_grammar>);
CHECK(ctparsing::is_valid<hello_grammar, "Hi, there!">);
CHECK(!ctparsing::is_valid<hello_grammar, "Hello">); // parse error
CHECK(!ctparsing::is_valid<hello_grammar,
                           "Hello, W0rld?">); // lex error: ? matches nothing
CHECK(!ctparsing::is_valid<hello_grammar, "">);

// grammar-text syntax errors
static constexpr ctll::fixed_string bad_unclosed = "start: (a\n";
static constexpr ctll::fixed_string bad_quant = "start: *\n";
static constexpr ctll::fixed_string bad_declare = "%declare A\n";
static constexpr ctll::fixed_string bad_string = "start: \"a\n";
static constexpr ctll::fixed_string bad_regex = "A: /a(/\nstart: A\n";
static constexpr ctll::fixed_string bad_range = "start: \"a\"..\"zz\"\n";
CHECK(!ctparsing::grammar_valid<bad_unclosed>);
CHECK(!ctparsing::grammar_valid<bad_quant>);
CHECK(!ctparsing::grammar_valid<bad_declare>);
CHECK(!ctparsing::grammar_valid<bad_string>);
CHECK(!ctparsing::grammar_valid<bad_regex>);
CHECK(!ctparsing::grammar_valid<bad_range>);

// grammar-structure errors, with a static diagnostic
static constexpr ctll::fixed_string bad_undefined = "start: missing\n";
CHECK(!ctparsing::grammar_valid<bad_undefined>);
CHECK(ctparsing::grammar_error<bad_undefined>() ==
      "ctparsing: reference to an undefined rule 'missing'");

static constexpr ctll::fixed_string bad_term =
    "start: A\nA: B\nB: A\n"; // recursive terminal
CHECK(!ctparsing::grammar_valid<bad_term>);

static constexpr ctll::fixed_string bad_import =
    "start: A\n%import notcommon.A\n";
CHECK(!ctparsing::grammar_valid<bad_import>);
CHECK(ctparsing::grammar_error<bad_import>() ==
      "ctparsing: %import supports only common.<NAME>");

static constexpr ctll::fixed_string bad_dup = "a: \"x\"\na: \"y\"\nstart: a\n";
CHECK(!ctparsing::grammar_valid<bad_dup>);

static constexpr ctll::fixed_string bad_option =
    "start: [[[A~40]~40]~40]\nA: \"a\"\n"; // it would leave 64,000 None
CHECK(ctparsing::grammar_error<bad_option>() ==
      "ctparsing: an optional part [...] has too many parts");

// templates
template <ctll::fixed_string Grammar>
constexpr bool is_refused(std::string_view message) {
  return ctparsing::grammar_error<Grammar>() == message;
}
CHECK(is_refused<"start: two{A, A}\ntwo{x}: x x\nA: \"a\"">(
    "ctparsing: wrong number of arguments for the rule 'two'"));
CHECK(is_refused<"start: two\ntwo{x}: x x\nA: \"a\"">(
    "ctparsing: a rule with parameters needs arguments 'two'"));
// A template is no rule, so nothing can start with it or put it in a terminal.
CHECK(ctparsing::is_valid<"start: two{A}\ntwo{x}: x x\nA: \"a\"", "aa">);
CHECK(
    !ctparsing::is_valid<"start: two{A}\ntwo{x}: x x\nA: \"a\"", "aa", "two">);
CHECK(is_refused<"start: A\ntwo{x}: x x\nA: two{\"a\"}">(
    "ctparsing: rule reference inside a terminal"));
CHECK(is_refused<"start: A\ntwo{x, x}: x x\nA: \"a\"">(
    "ctparsing: two parameters have the same name 'x'"));
CHECK(is_refused<"start: A\ntwo{start}: A\nA: \"a\"">(
    "ctparsing: a parameter has the name of a rule 'start'"));
CHECK(is_refused<"start: A\ntwo{X}: X X\nA: \"a\"">(
    "ctparsing: the grammar text is not valid Lark at line 2, column 5: a "
    "parameter is written like a rule, in lower case\n"
    "  two{X}: X X\n"
    "      ^"));
CHECK(is_refused<"start: two{A, (A A)}\ntwo{x}: x x\nA: \"a\"">(
    "ctparsing: the grammar text is not valid Lark at line 1, column 15: an "
    "argument is a name, a text or a regex\n"
    "  start: two{A, (A A)}\n"
    "                ^"));
CHECK(is_refused<"start: two{two{A}\ntwo{x}: x x\nA: \"a\"">(
    "ctparsing: the grammar text is not valid Lark at line 1, column 11: this "
    "is "
    "never closed\n"
    "  start: two{two{A}\n"
    "            ^"));
// each use asks for one that is larger
CHECK(is_refused<"start: a{A}\na{x}: x a{b{x}}\nb{x}: x \"b\"\nA: \"a\"">(
    "ctparsing: grammar too large (uses of templates)"));

// a missing start rule is caught per parse (the rule may be named)
static constexpr ctll::fixed_string other_start_g = "thing: \"x\"\n";
CHECK(ctparsing::grammar_valid<other_start_g>);
CHECK(!ctparsing::is_valid<other_start_g, "x">);         // no rule "start"
CHECK(ctparsing::is_valid<other_start_g, "x", "thing">); // explicit start
CHECK(!ctparsing::is_valid<"start: two{\"x\"}\ntwo{x}: x", "x",
                           "two">); // template

// ---------------------------------------------------------------------------
// the calculator: left recursion, aliases, ? inlining, associativity
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string calc_grammar = R"x(
?start: expr
?expr: expr "+" term   -> add
     | expr "-" term   -> sub
     | term
?term: term "*" atom   -> mul
     | term "/" atom   -> div
     | atom
?atom: NUMBER
     | "(" expr ")"
NUMBER: /[0-9]+(\.[0-9]+)?/
%ignore /[ \t]/
)x";
using calc = ctparsing::lark<calc_grammar>;
CHECK(calc::valid);

constexpr auto expr = ctparsing::parse<calc_grammar, "1 + 2 * (3 - 4) / 5">();
CHECK(expr.data() == "add");
CHECK(expr.child<0>().value() == "1");
CHECK(expr.child<1>().data() == "div");
CHECK(expr.child<1>().child<0>().data() == "mul");
CHECK(expr.child<1>().child<0>().child<1>().data() == "sub");

// left recursion gives left associativity: 1-2-3 is (1-2)-3
constexpr auto assoc = ctparsing::parse<calc_grammar, "1-2-3">();
CHECK(assoc.data() == "sub");
CHECK(assoc.child<0>().data() == "sub");
CHECK(assoc.child<1>().value() == "3");

// ? collapses single children all the way down: "42" is just a token
constexpr auto fortytwo = ctparsing::parse<calc_grammar, "42">();
CHECK(fortytwo.is_token());
CHECK(fortytwo.value() == "42");
CHECK(fortytwo.repr() == "Token('NUMBER', '42')");

// ---------------------------------------------------------------------------
// tree shaping: star splicing, _rules, ! keeping, [maybe], empty rules
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string shape_grammar = R"x(
start: w* bang? _pair?
w: WORD
!bang: "!" WORD
_pair: "(" WORD ")"
WORD: /[a-z]+/
%ignore " "
)x";
using shape = ctparsing::lark<shape_grammar>;
CHECK(shape::valid);

constexpr auto shaped = ctparsing::parse<shape_grammar, "aa bb !cc (dd)">();
// w(aa), w(bb), bang(!, cc), dd  -- quantifiers spliced, _pair inlined
CHECK(shaped.child_count() == 4);
CHECK(shaped.child<0>().data() == "w");
CHECK(shaped.child<2>().data() == "bang");
CHECK(shaped.child<2>().child_count() == 2); // ! keeps "!"
CHECK(shaped.child<2>().child<0>().value() == "!");
CHECK(shaped.child<3>().is_token()); // spliced from _pair
CHECK(shaped.child<3>().value() == "dd");

CHECK(ctparsing::parse<shape_grammar, "aa">().child_count() == 1);
CHECK(ctparsing::parse<shape_grammar, "">().child_count() == 0);
CHECK(ctparsing::parse<shape_grammar, "">().empty());
CHECK(ctparsing::parse<shape_grammar, "">().repr() == "Tree('start', [])");

// get / count / contains by data name
CHECK(shaped.contains<"bang">());
CHECK(!shaped.contains<"nope">());
CHECK(shaped.count<"w">() == 2);
CHECK(shaped.get<"bang">().child<1>().value() == "cc");

// for_each_child visits every child with its own type
constexpr size_t token_children = [] {
  size_t n = 0;
  ctparsing::for_each_child(shaped, [&](auto child) {
    if constexpr (decltype(child)::node_kind == ctparsing::kind::token) {
      ++n;
    }
  });
  return n;
}();
CHECK(token_children == 1);

// ---------------------------------------------------------------------------
// ambiguity resolves to the first-listed alternative
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string amb_grammar = R"(
start: a | b
a: "x"
b: "x"
)";
constexpr auto amb = ctparsing::parse<amb_grammar, "x">();
CHECK(amb.child<0>().data() == "a");

// of the ways that remain, the one whose first symbols are the longest, also
// when a shorter one is found first
constexpr ctll::fixed_string split_grammar = R"(
    start: a b c
    a: X*
    b: X*
    c: X*
    X: "x"
)";
CHECK(ctparsing::parse<split_grammar, "xx">().repr() ==
      "Tree('start', [Tree('a', [Token('X', 'x'), Token('X', 'x')]), "
      "Tree('b', []), Tree('c', [])])");

// the first alternative counts, also when it takes more rules to get there
constexpr ctll::fixed_string detour_grammar = R"(
    start: c | a
    c: b
    b: X
    a: X
    X: "x"
)";
CHECK(ctparsing::parse<detour_grammar, "x">().repr() ==
      "Tree('start', [Tree('c', [Tree('b', [Token('X', 'x')])])])");

// ---------------------------------------------------------------------------
// rules that can be a part of themselves without reading anything
// ---------------------------------------------------------------------------

constexpr ctll::fixed_string circle_grammar = R"(
    start: a
    a: a | X
    X: "x"
)";
CHECK(ctparsing::parse<circle_grammar, "x">().repr() ==
      "Tree('start', [Tree('a', [Token('X', 'x')])])");

constexpr ctll::fixed_string empty_loop_grammar = R"(
    start: (X*)*
    X: "x"
)";
CHECK(ctparsing::parse<empty_loop_grammar, "">().repr() == "Tree('start', [])");
CHECK(ctparsing::parse<empty_loop_grammar, "xx">().repr() ==
      "Tree('start', [Token('X', 'x'), Token('X', 'x')])");

// ---------------------------------------------------------------------------
// groups in groups of the same kind
// ---------------------------------------------------------------------------

constexpr ctll::fixed_string nested_grammar = R"(
    start: many | more | maybe | either | twice
    many: ((A B*)* C)*
    more: "+" ((A B+)+ C)+
    maybe: "?" [A [B [C]]]
    either: "|" (A | (B | (C | "d" A)))
    twice: "~" ((A ~ 2 B) ~ 1..2 C) ~ 2
    A: "a"
    B: "b"
    C: "c"
)";

template <ctll::fixed_string Text>
constexpr bool reads(std::string_view rule, std::size_t tokens) {
  constexpr auto part =
      ctparsing::parse<nested_grammar, Text>().template child<0>();
  return part.data() == rule && part.child_count() == tokens;
}
CHECK(reads<"abbacac">("many", 7));
CHECK(reads<"+ababbcabc">("more", 9));
CHECK(reads<"?">("maybe", 3)); // A, B and C leave a None
CHECK(reads<"?ab">("maybe", 3));
CHECK(reads<"?abc">("maybe", 3));
CHECK(reads<"|c">("either", 1));
CHECK(reads<"|da">("either", 1));
CHECK(reads<"~aabcaabaabc">("twice", 11));
CHECK(!ctparsing::is_valid<nested_grammar, "~aabc">);

// ---------------------------------------------------------------------------
// long lists and deep nesting
// ---------------------------------------------------------------------------

constexpr ctll::fixed_string list_grammar = R"(
    start: list
    ?value: list | N
    list: "[" [value ("," value)*] "]"
    N: /[0-9]/
)";

template <std::size_t Elements> constexpr auto long_list() {
  char32_t text[2 * Elements + 2]{};
  for (std::size_t i = 0; i < 2 * Elements; ++i) {
    text[i] = i % 2 == 1 ? U'1' : U',';
  }
  text[0] = U'[';
  text[2 * Elements] = U']';
  return ctll::fixed_string(text);
}
template <std::size_t Depth> constexpr auto deep_list() {
  char32_t text[2 * Depth + 1]{};
  for (std::size_t i = 0; i < 2 * Depth; ++i) {
    text[i] = i < Depth ? U'[' : U']';
  }
  return ctll::fixed_string(text);
}
CHECK(ctparsing::parse<list_grammar, long_list<300>()>()
          .child<0>()
          .child_count() == 300);
CHECK(ctparsing::is_valid<list_grammar, long_list<1000>()>);
CHECK(ctparsing::is_valid<list_grammar, deep_list<300>()>);

// ---------------------------------------------------------------------------
// terminals: priorities, keywords vs patterns, ranges, ci, imports
// ---------------------------------------------------------------------------

// longest match wins; on a tie a literal beats a pattern (keywords)
static constexpr ctll::fixed_string kw_grammar = R"(
start: item+
?item: "if" -> kw
     | NAME
NAME: /[a-z]+/
%ignore " "
)";
constexpr auto kws = ctparsing::parse<kw_grammar, "if iffy">();
CHECK(kws.child<0>().data() == "kw");
CHECK(kws.child<1>().is_token());
CHECK(kws.child<1>().value() == "iffy");

// an explicit priority outranks the tie-break
static constexpr ctll::fixed_string prio_grammar = R"(
start: T+
T.2: /a./
U: /ab/
%ignore " "
)";
constexpr auto prio = ctparsing::parse<prio_grammar, "ab">();
CHECK(prio.child<0>().type() == "T");

// "a".."z" ranges, "..."i case-insensitivity, ~ repetition
static constexpr ctll::fixed_string misc_grammar = R"(
start: LETTER BOOL PIN
LETTER: "a".."f"
BOOL: "true"i
PIN: DIGIT ~ 4
DIGIT: "0".."9"
%ignore " "
)";
using misc = ctparsing::lark<misc_grammar>;
CHECK(misc::valid);
constexpr auto miscd = ctparsing::parse<misc_grammar, "c TRUE 1234">();
CHECK(miscd.child<0>().value() == "c");
CHECK(miscd.child<1>().value() == "TRUE");
CHECK(miscd.child<2>().value() == "1234");
CHECK(!misc::matches<"g TRUE 1234">); // out of range
CHECK(!misc::matches<"c TRUE 123">);  // ~ 4 means exactly 4

// %import common terminals, aliased and listed
static constexpr ctll::fixed_string imports_grammar = R"(
start: NAME "=" (SIGNED_NUMBER | ESCAPED_STRING)
%import common.CNAME -> NAME
%import common (SIGNED_NUMBER, ESCAPED_STRING, WS)
%ignore WS
)";
using imports = ctparsing::lark<imports_grammar>;
CHECK(imports::valid);
CHECK(imports::matches<"x_1 = -3.5e2">);
// MSVC can't read a raw string in an argument of a macro
static constexpr ctll::fixed_string imports_text = R"(s = "hi \" there")";
CHECK(imports::matches<imports_text>);
CHECK(!imports::matches<"1x = 2">);

// a literal in a rule is the terminal that is defined as this literal, but
// its token is dropped, as in lark
static constexpr ctll::fixed_string merge_grammar = R"(
start: "let" LET
LET: "let"
%ignore " "
)";
constexpr auto merged = ctparsing::parse<merge_grammar, "let let">();
CHECK(merged.child_count() == 1);
CHECK(merged.child<0>().type() == "LET");

// _TERMINALS are filtered like anonymous ones
static constexpr ctll::fixed_string uterm_grammar = R"(
start: WORD _NL WORD
_NL: /\n/
WORD: /[a-z]+/
)";
constexpr auto uterm = ctparsing::parse<uterm_grammar, "ab\ncd">();
CHECK(uterm.child_count() == 2);

// ---------------------------------------------------------------------------
// regex subset: classes, escapes, dot, alternation, {n,m}, flags
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string rx_grammar = R"x(
start: T+
T: /[a-c]x?(y|z){1,2}|\d\.\w/s
%ignore " "
)x";
using rx = ctparsing::lark<rx_grammar>;
CHECK(rx::valid);
CHECK(rx::matches<"axy">);
CHECK(rx::matches<"byz azz">);
CHECK(rx::matches<"1.a">);
CHECK(!rx::matches<"dxy">);
CHECK(!rx::matches<"1_a">);

// zero-width negative lookahead (?!...): 'a', then (assert next is not
// 'b'), then any char - the template-literal `\$(?!\{)` idiom in the
// small.
static constexpr ctll::fixed_string nla_grammar = R"x(
start: T+
T: /a(?!b)./
)x";
using nla = ctparsing::lark<nla_grammar>;
CHECK(nla::valid);
CHECK(nla::matches<"ac">);  // a, next(c) != b, . = c
CHECK(!nla::matches<"ab">); // a, next(b) == b -> assertion fails

// positive lookahead (?=...): a digit that IS followed by 'x', then x
static constexpr ctll::fixed_string pla_grammar = R"x(
start: T+
T: /\d(?=x)x/
)x";
using pla = ctparsing::lark<pla_grammar>;
CHECK(pla::valid);
CHECK(pla::matches<"5x">);
CHECK(!pla::matches<"5y">);

// one in another: an 'a' before a 'b' that has no 'c' after it
constexpr ctll::fixed_string nested_lookahead_grammar = R"(
    start: (T | U)+
    T: /a(?=b(?!c))/
    U: /[abcd]/
)";
CHECK(ctparsing::parse<nested_lookahead_grammar, "abd">().repr() ==
      "Tree('start', [Token('T', 'a'), Token('U', 'b'), Token('U', 'd')])");
CHECK(ctparsing::parse<nested_lookahead_grammar, "abc">().repr() ==
      "Tree('start', [Token('U', 'a'), Token('U', 'b'), Token('U', 'c')])");

// case-insensitive negated classes: the closure applies to the
// members before the complement, so [^a]i excludes both cases
static constexpr ctll::fixed_string cin_grammar = R"(
start: T
T: /[^a]/i
)";
using cin = ctparsing::lark<cin_grammar>;
CHECK(cin::valid);
CHECK(cin::matches<"b">);
CHECK(cin::matches<"Z">);
CHECK(!cin::matches<"a">);
CHECK(!cin::matches<"A">);

// multi-line content and comments in the grammar text itself
static constexpr ctll::fixed_string commented_grammar = R"(
// a grammar with comments
start: word          // trailing comment
     | word word     // two words

word: /[a-z]+/       // the word rule
%ignore " "
)";
CHECK(ctparsing::grammar_valid<commented_grammar>);
CHECK(ctparsing::is_valid<commented_grammar, "one two">);

// ---------------------------------------------------------------------------
// a real grammar: JSON, from the lark tutorial
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string json_grammar = R"(
?value: dict
      | list
      | ESCAPED_STRING -> string
      | SIGNED_NUMBER  -> number
      | "true"         -> true
      | "false"        -> false
      | "null"         -> null

list: "[" [value ("," value)*] "]"
dict: "{" [pair ("," pair)*] "}"
pair: ESCAPED_STRING ":" value

%import common.ESCAPED_STRING
%import common.SIGNED_NUMBER
%import common.WS
%ignore WS
)";
using json = ctparsing::lark<json_grammar>;
CHECK(json::valid);

constexpr auto jdoc = ctparsing::parse<
    json_grammar,
    R"({"name": "ctparsing", "tags": ["fast", true], "n": -42.5})", "value">();
CHECK(jdoc.data() == "dict");
CHECK(jdoc.count<"pair">() == 3);
CHECK(jdoc.child<0>().child<0>().value() == "\"name\"");
CHECK(jdoc.child<1>().child<1>().data() == "list");
CHECK(jdoc.child<1>().child<1>().child<1>().data() == "true");
CHECK(jdoc.child<2>().child<1>().child<0>().value() == "-42.5");
CHECK(json::matches<"[]", "value">);
CHECK(json::matches<"[1, [2, {}], \"x\"]", "value">);
CHECK(!json::matches<"[1,]", "value">);
CHECK(!json::matches<"{1: 2}", "value">);

// ---------------------------------------------------------------------------
// contextual lexing: the lexer only considers terminals the parse
// expects, so one spelling can lex differently by position
// ---------------------------------------------------------------------------

// "true" is a keyword at value positions and a plain NAME at key
// positions - a basic lexer cannot do this
static constexpr ctll::fixed_string ctx_grammar = R"(
start: pair+
pair: NAME ":" value
?value: "true"  -> yes
      | "false" -> no
      | NAME    -> ref
NAME: /[a-z]+/
%ignore " "
)";
using ctxp = ctparsing::lark<ctx_grammar>;
CHECK(ctxp::valid);
constexpr auto ctx =
    ctparsing::parse<ctx_grammar, "true: false flag: true other: name">();
CHECK(ctx.child_count() == 3);
CHECK(ctx.child<0>().child<0>().type() == "NAME");
CHECK(ctx.child<0>().child<0>().value() == "true"); // key: a NAME
CHECK(ctx.child<0>().child<1>().data() == "no");    // value: keyword
CHECK(ctx.child<1>().child<1>().data() == "yes");
CHECK(ctx.child<2>().child<1>().data() == "ref");

// XML-style tag-vs-text: TEXT would swallow attribute syntax under a
// context-free lexer; contextually it only applies inside content,
// and content whitespace survives while inter-attribute whitespace is
// ignored
static constexpr ctll::fixed_string xmlish_grammar = R"x(
?start: element
element: TAG_OPEN attr* ">" (TEXT | element)* CLOSE_TAG
attr: NAME "=" STRING
TAG_OPEN: /<[a-z]+/
CLOSE_TAG: /<\/[a-z]+>/
NAME: /[a-z]+/
STRING: /"[^"]*"/
TEXT: /[^<]+/
%ignore /[ 	]+/
)x";
using xmlish = ctparsing::lark<xmlish_grammar>;
CHECK(xmlish::valid);
constexpr auto xdoc =
    ctparsing::parse<xmlish_grammar,
                     R"(<a x="1" y="2">hello <b>world</b></a>)">();
CHECK(xdoc.data() == "element");
CHECK(xdoc.count<"attr">() == 2);
CHECK(xdoc.get<"attr">().child<0>().value() == "x");
CHECK(xdoc.child<0>().type() == "TAG_OPEN");
CHECK(xdoc.child<3>().type() == "TEXT");
CHECK(xdoc.child<3>().value() == "hello "); // space kept
CHECK(xdoc.child<4>().data() == "element"); // nested <b>
CHECK(xdoc.child<4>().child<0>().value() == "<b");
CHECK(!xmlish::matches<"<a x=1></a>">); // unquoted attr
CHECK(!xmlish::matches<"<a>text">);     // unclosed

// ---------------------------------------------------------------------------
// diagnostics: error_info, error_message, grammar_error_info
// ---------------------------------------------------------------------------

// a successful parse reports nothing
CHECK(ctparsing::error_info<hello_grammar, "Hello, World!">().ok());
CHECK(ctparsing::error_info<hello_grammar, "Hello, World!">().kind ==
      ctparsing::error_kind::none);
CHECK(ctparsing::error_message<hello_grammar, "Hello, World!">() == "");

// a lexical error knows its kind, offset, line, column and what was
// expected instead ('?' matches nothing where "!" should be)
constexpr auto lex_err =
    ctparsing::error_info<hello_grammar, "Hello, W0rld?">();
CHECK(!lex_err.ok());
CHECK(lex_err.kind == ctparsing::error_kind::lex);
CHECK(lex_err.position == 12);
CHECK(lex_err.line == 1 && lex_err.column == 13);
CHECK(lex_err.expected_count == 1 && lex_err.expected[0] == "!");
CHECK(ctparsing::to_string(lex_err.kind) == "lexical error");

// exhausted input is a syntax error pointing one past the input
constexpr auto eof_err = ctparsing::error_info<hello_grammar, "Hello">();
CHECK(eof_err.kind == ctparsing::error_kind::parse);
CHECK(eof_err.position == 5 && eof_err.line == 1 && eof_err.column == 6);
CHECK(eof_err.expected_count == 1 && eof_err.expected[0] == ",");

// the rendered message: location, source snippet with a caret, and the
// expected terminals (anonymous literals quoted, named terminals named)
CHECK(ctparsing::error_message<hello_grammar, "Hello">() ==
      "ctparsing: syntax error at line 1, column 6: unexpected end of input\n"
      "  Hello\n"
      "       ^\n"
      "expected: ','");
CHECK(ctparsing::error_message<hello_grammar, "Hello, W0rld?">() ==
      "ctparsing: lexical error at line 1, column 13: no expected terminal "
      "matches\n"
      "  Hello, W0rld?\n"
      "              ^\n"
      "expected: '!'");
CHECK(ctparsing::error_message<hello_grammar, "">() ==
      "ctparsing: syntax error at line 1, column 1: unexpected end of input\n"
      "  \n"
      "  ^\n"
      "expected: WORD");

// positions are line/column aware across multi-line input
constexpr auto ml_err =
    ctparsing::error_info<json_grammar, "[1,\n 2,]", "value">();
CHECK(ml_err.kind == ctparsing::error_kind::lex);
CHECK(ml_err.position == 7 && ml_err.line == 2 && ml_err.column == 4);
CHECK(ml_err.expected_count == 7 && ml_err.expected_total == 7);
CHECK(ml_err.expected[0] == "ESCAPED_STRING" && ml_err.expected[6] == "{");
CHECK(ctparsing::error_message<json_grammar, "[1,\n 2,]", "value">() ==
      "ctparsing: lexical error at line 2, column 4: no expected terminal "
      "matches\n"
      "   2,]\n"
      "     ^\n"
      "expected: ESCAPED_STRING, SIGNED_NUMBER, 'true', 'false', 'null', '[', "
      "'{'");

// grammar failures flow through the same queries
CHECK(ctparsing::error_info<bad_undefined, "x">().kind ==
      ctparsing::error_kind::bad_grammar);
CHECK(ctparsing::error_message<bad_undefined, "x">() ==
      "ctparsing: reference to an undefined rule 'missing'");
CHECK(ctparsing::error_info<other_start_g, "x">().kind ==
      ctparsing::error_kind::no_start_rule);
CHECK(ctparsing::error_message<other_start_g, "x">() ==
      "ctparsing: the start rule 'start' is not defined in the grammar");

// grammar_error_info gives the line and column IN THE GRAMMAR TEXT for
// Lark syntax errors (bad_string is `start: "a`, whose quotation mark is
// never closed)
constexpr auto gtxt_err = ctparsing::grammar_error_info<bad_string>();
CHECK(gtxt_err.kind == ctparsing::error_kind::bad_grammar_text);
CHECK(gtxt_err.position == 7 && gtxt_err.line == 1 && gtxt_err.column == 8);
CHECK(ctparsing::grammar_error_info<bad_undefined>().kind ==
      ctparsing::error_kind::bad_grammar);
CHECK(ctparsing::grammar_error_info<hello_grammar>().ok());

// interpolated grammar diagnostics name the offending symbol
CHECK(ctparsing::grammar_error<bad_dup>() ==
      "ctparsing: duplicate rule definition 'a'");

// ---------------------------------------------------------------------------
// debugging: traced_parse, dump_tokens, dump_grammar
// ---------------------------------------------------------------------------

// traced_parse reruns the parse with a recording log; the same call
// also runs at runtime for stepping through under a debugger
constexpr auto traced_ok =
    ctparsing::debug::traced_parse<hello_grammar, "Hello, World!">();
CHECK(traced_ok.ok);
CHECK(traced_ok.error.ok());
CHECK(traced_ok.log.events > 0 && !traced_ok.log.truncated);

constexpr auto traced_bad =
    ctparsing::debug::traced_parse<hello_grammar, "Hello, W0rld?">();
CHECK(!traced_bad.ok);
CHECK(traced_bad.error.kind == ctparsing::error_kind::lex);
CHECK(traced_bad.error.line == 1 && traced_bad.error.column == 13);
CHECK(traced_bad.log.view().find("lex: token (offset, length) WORD 0 5") !=
      std::string_view::npos);
CHECK(traced_bad.log.view().find("lex: no terminal matches (offset) 12") !=
      std::string_view::npos);

// dump_tokens shows what the contextual lexer produced (and where it
// stopped, on a failing input)
CHECK(ctparsing::debug::dump_tokens<hello_grammar, "Hello, World!">() ==
      "WORD 'Hello' @0..5\n"
      "COMMA ',' @5..6\n"
      "WORD 'World' @7..12\n"
      "BANG '!' @12..13\n");
CHECK(ctparsing::debug::dump_tokens<hello_grammar, "Hello, W0rld?">() ==
      "WORD 'Hello' @0..5\n"
      "COMMA ',' @5..6\n"
      "WORD 'W0rld' @7..12\n"
      "! lexical error at offset 12\n");

// dump_grammar shows the lowered tables the Earley parser actually runs
CHECK(ctparsing::debug::dump_grammar<hello_grammar>() ==
      "terminal WORD\n"
      "terminal __IGNORE_0 ' ' %ignore\n"
      "terminal COMMA ','\n"
      "terminal BANG '!'\n"
      "start: WORD COMMA WORD BANG\n");

// an optional part is a rule of its own, which leaves None if it is empty
CHECK(ctparsing::debug::dump_grammar<
          "start: A [B C]\nA: \"a\"\nB: \"b\"\nC: \"c\"">() ==
      "terminal A\n"
      "terminal B\n"
      "terminal C\n"
      "__h0: B C\n"
      "__h0: None None\n"
      "start: A __h0\n");

// loops that read the same, and keep the same of it, are one rule
CHECK(ctparsing::debug::dump_grammar<"start: A* B A*\nA: \"a\"\nB: \"b\"">() ==
      "terminal A\n"
      "terminal B\n"
      "__h0: __h0 A\n"
      "__h0:\n"
      "start: __h0 B __h0\n");

TEST(debug, parses_a_text_at_run_time) {
  const auto parsed =
      ctparsing::debug::parse_runtime<hello_grammar>("Ahoy, Sailor!");
  ASSERT_TRUE(parsed.ok);
  ASSERT_EQ(parsed.tokens.size(), 4u);
  EXPECT_EQ(parsed.tokens[2].value, "Sailor");
  EXPECT_EQ(parsed.tokens[2].offset, 6u);
}

TEST(debug, says_what_was_expected_at_run_time) {
  const auto parsed =
      ctparsing::debug::parse_runtime<hello_grammar>("Ahoy Sailor!");
  ASSERT_FALSE(parsed.ok);
  EXPECT_EQ(parsed.error.kind, ctparsing::error_kind::lex);
  EXPECT_EQ(parsed.error.column, 6u);
  ASSERT_EQ(parsed.error.expected_count, 1u);
  EXPECT_EQ(parsed.error.expected[0], ",");
}

#endif
