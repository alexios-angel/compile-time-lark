// The ctlark test battery. Compilation IS the test: every claim is a
// static_assert, so a successful build means a passing suite.
//
// The string-literal NTTP spelling used throughout is C++20; under
// C++17 this file compiles to nothing and cxx17.cpp covers the
// variable-form API instead.
#include <ctlark.hpp>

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

constexpr auto hello = ctlark::parse<hello_grammar, "Hello, World!">();

static_assert(hello.repr() ==
              "Tree(start, [Token(WORD, 'Hello'), Token(WORD, 'World')])");
static_assert(hello.pretty() == "start\n  Hello\n  World\n");

static_assert(hello.data() == "start");
static_assert(hello.child_count() == 2);
static_assert(!hello.empty());
static_assert(hello.is_tree() && !hello.is_token());
static_assert(decltype(hello)::node_kind == ctlark::kind::tree);
static_assert(hello.child<0>().is_token());
static_assert(hello.child<0>().type() == "WORD");
static_assert(hello.child<0>().value() == "Hello");
static_assert(hello.child<0>().size() == 5);
static_assert(hello.child<1>().value() == "World");
static_assert(hello.child<0>() == "Hello"sv);
static_assert("World"sv == hello.child<1>());
static_assert(hello.child<0>().repr() == "Token(WORD, 'Hello')");

// the same parse through the Python-flavoured spelling is the same type
using hello_parser = ctlark::lark<hello_grammar>;
static_assert(hello_parser::valid);
static_assert(hello_parser::error() == "");
constexpr auto hello2 = hello_parser::parse<"Hello, World!">();
static_assert(std::is_same_v<decltype(hello), decltype(hello2)>);
static_assert(hello_parser::matches<"Ahoy, Sailor!">);
static_assert(!hello_parser::matches<"Hello World!">);

// ---------------------------------------------------------------------------
// validity as a bool, and what it rejects
// ---------------------------------------------------------------------------

static_assert(ctlark::grammar_valid<hello_grammar>);
static_assert(ctlark::is_valid<hello_grammar, "Hi, there!">);
static_assert(!ctlark::is_valid<hello_grammar, "Hello">); // parse error
static_assert(!ctlark::is_valid<
              hello_grammar, "Hello, W0rld?">); // lex error: ? matches nothing
static_assert(!ctlark::is_valid<hello_grammar, "">);

// grammar-text syntax errors
static constexpr ctll::fixed_string bad_unclosed = "start: (a\n";
static constexpr ctll::fixed_string bad_quant = "start: *\n";
static constexpr ctll::fixed_string bad_declare = "%declare A\n";
static constexpr ctll::fixed_string bad_string = "start: \"a\n";
static constexpr ctll::fixed_string bad_regex = "A: /a(/\nstart: A\n";
static constexpr ctll::fixed_string bad_range = "start: \"a\"..\"zz\"\n";
static_assert(!ctlark::grammar_valid<bad_unclosed>);
static_assert(!ctlark::grammar_valid<bad_quant>);
static_assert(!ctlark::grammar_valid<bad_declare>);
static_assert(!ctlark::grammar_valid<bad_string>);
static_assert(!ctlark::grammar_valid<bad_regex>);
static_assert(!ctlark::grammar_valid<bad_range>);

// grammar-structure errors, with a static diagnostic
static constexpr ctll::fixed_string bad_undefined = "start: missing\n";
static_assert(!ctlark::grammar_valid<bad_undefined>);
static_assert(ctlark::grammar_error<bad_undefined>() ==
              "ctlark: reference to an undefined rule 'missing'");

static constexpr ctll::fixed_string bad_term =
    "start: A\nA: B\nB: A\n"; // recursive terminal
static_assert(!ctlark::grammar_valid<bad_term>);

static constexpr ctll::fixed_string bad_import =
    "start: A\n%import notcommon.A\n";
static_assert(!ctlark::grammar_valid<bad_import>);
static_assert(ctlark::grammar_error<bad_import>() ==
              "ctlark: %import supports only common.<NAME>");

static constexpr ctll::fixed_string bad_dup = "a: \"x\"\na: \"y\"\nstart: a\n";
static_assert(!ctlark::grammar_valid<bad_dup>);

// a missing start rule is caught per parse (the rule may be named)
static constexpr ctll::fixed_string other_start_g = "thing: \"x\"\n";
static_assert(ctlark::grammar_valid<other_start_g>);
static_assert(!ctlark::is_valid<other_start_g, "x">);         // no rule "start"
static_assert(ctlark::is_valid<other_start_g, "x", "thing">); // explicit start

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
using calc = ctlark::lark<calc_grammar>;
static_assert(calc::valid);

constexpr auto expr = calc::parse<"1 + 2 * (3 - 4) / 5">();
static_assert(expr.data() == "add");
static_assert(expr.child<0>().value() == "1");
static_assert(expr.child<1>().data() == "div");
static_assert(expr.child<1>().child<0>().data() == "mul");
static_assert(expr.child<1>().child<0>().child<1>().data() == "sub");

// left recursion gives left associativity: 1-2-3 is (1-2)-3
constexpr auto assoc = calc::parse<"1-2-3">();
static_assert(assoc.data() == "sub");
static_assert(assoc.child<0>().data() == "sub");
static_assert(assoc.child<1>().value() == "3");

// ? collapses single children all the way down: "42" is just a token
constexpr auto fortytwo = calc::parse<"42">();
static_assert(fortytwo.is_token());
static_assert(fortytwo.value() == "42");
static_assert(fortytwo.repr() == "Token(NUMBER, '42')");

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
using shape = ctlark::lark<shape_grammar>;
static_assert(shape::valid);

constexpr auto shaped = shape::parse<"aa bb !cc (dd)">();
// w(aa), w(bb), bang(!, cc), dd  -- quantifiers spliced, _pair inlined
static_assert(shaped.child_count() == 4);
static_assert(shaped.child<0>().data() == "w");
static_assert(shaped.child<2>().data() == "bang");
static_assert(shaped.child<2>().child_count() == 2); // ! keeps "!"
static_assert(shaped.child<2>().child<0>().value() == "!");
static_assert(shaped.child<3>().is_token()); // spliced from _pair
static_assert(shaped.child<3>().value() == "dd");

static_assert(shape::parse<"aa">().child_count() == 1);
static_assert(shape::parse<"">().child_count() == 0);
static_assert(shape::parse<"">().empty());
static_assert(shape::parse<"">().repr() == "Tree(start, [])");

// get / count / contains by data name
static_assert(shaped.contains<"bang">());
static_assert(!shaped.contains<"nope">());
static_assert(shaped.count<"w">() == 2);
static_assert(shaped.get<"bang">().child<1>().value() == "cc");

// for_each_child visits every child with its own type
constexpr size_t token_children = [] {
  size_t n = 0;
  ctlark::for_each_child(shaped, [&](auto child) {
    if constexpr (decltype(child)::node_kind == ctlark::kind::token) {
      ++n;
    }
  });
  return n;
}();
static_assert(token_children == 1);

// ---------------------------------------------------------------------------
// ambiguity resolves to the first-listed alternative
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string amb_grammar = R"(
start: a | b
a: "x"
b: "x"
)";
constexpr auto amb = ctlark::parse<amb_grammar, "x">();
static_assert(amb.child<0>().data() == "a");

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
constexpr auto kws = ctlark::parse<kw_grammar, "if iffy">();
static_assert(kws.child<0>().data() == "kw");
static_assert(kws.child<1>().is_token());
static_assert(kws.child<1>().value() == "iffy");

// an explicit priority outranks the tie-break
static constexpr ctll::fixed_string prio_grammar = R"(
start: T+
T.2: /a./
U: /ab/
%ignore " "
)";
constexpr auto prio = ctlark::parse<prio_grammar, "ab">();
static_assert(prio.child<0>().type() == "T");

// "a".."z" ranges, "..."i case-insensitivity, ~ repetition
static constexpr ctll::fixed_string misc_grammar = R"(
start: LETTER BOOL PIN
LETTER: "a".."f"
BOOL: "true"i
PIN: DIGIT ~ 4
DIGIT: "0".."9"
%ignore " "
)";
using misc = ctlark::lark<misc_grammar>;
static_assert(misc::valid);
constexpr auto miscd = misc::parse<"c TRUE 1234">();
static_assert(miscd.child<0>().value() == "c");
static_assert(miscd.child<1>().value() == "TRUE");
static_assert(miscd.child<2>().value() == "1234");
static_assert(!misc::matches<"g TRUE 1234">); // out of range
static_assert(!misc::matches<"c TRUE 123">);  // ~ 4 means exactly 4

// %import common terminals, aliased and listed
static constexpr ctll::fixed_string imports_grammar = R"(
start: NAME "=" (SIGNED_NUMBER | ESCAPED_STRING)
%import common.CNAME -> NAME
%import common (SIGNED_NUMBER, ESCAPED_STRING, WS)
%ignore WS
)";
using imports = ctlark::lark<imports_grammar>;
static_assert(imports::valid);
static_assert(imports::matches<"x_1 = -3.5e2">);
static_assert(imports::matches<R"(s = "hi \" there")">);
static_assert(!imports::matches<"1x = 2">);

// keyword merging: a literal in a rule reuses the terminal defined as
// that literal, so the token keeps its name
static constexpr ctll::fixed_string merge_grammar = R"(
start: "let"
LET: "let"
)";
constexpr auto merged = ctlark::parse<merge_grammar, "let">();
static_assert(merged.child_count() == 1); // named terminals are kept
static_assert(merged.child<0>().type() == "LET");

// _TERMINALS are filtered like anonymous ones
static constexpr ctll::fixed_string uterm_grammar = R"(
start: WORD _NL WORD
_NL: /\n/
WORD: /[a-z]+/
)";
constexpr auto uterm = ctlark::parse<uterm_grammar, "ab\ncd">();
static_assert(uterm.child_count() == 2);

// ---------------------------------------------------------------------------
// regex subset: classes, escapes, dot, alternation, {n,m}, flags
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string rx_grammar = R"x(
start: T+
T: /[a-c]x?(y|z){1,2}|\d\.\w/s
%ignore " "
)x";
using rx = ctlark::lark<rx_grammar>;
static_assert(rx::valid);
static_assert(rx::matches<"axy">);
static_assert(rx::matches<"byz azz">);
static_assert(rx::matches<"1.a">);
static_assert(!rx::matches<"dxy">);
static_assert(!rx::matches<"1_a">);

// zero-width negative lookahead (?!...): 'a', then (assert next is not
// 'b'), then any char - the template-literal `\$(?!\{)` idiom in the
// small.
static constexpr ctll::fixed_string nla_grammar = R"x(
start: T+
T: /a(?!b)./
)x";
using nla = ctlark::lark<nla_grammar>;
static_assert(nla::valid);
static_assert(nla::matches<"ac">);  // a, next(c) != b, . = c
static_assert(!nla::matches<"ab">); // a, next(b) == b -> assertion fails

// positive lookahead (?=...): a digit that IS followed by 'x', then x
static constexpr ctll::fixed_string pla_grammar = R"x(
start: T+
T: /\d(?=x)x/
)x";
using pla = ctlark::lark<pla_grammar>;
static_assert(pla::valid);
static_assert(pla::matches<"5x">);
static_assert(!pla::matches<"5y">);

// case-insensitive negated classes: the closure applies to the
// members before the complement, so [^a]i excludes both cases
static constexpr ctll::fixed_string cin_grammar = R"(
start: T
T: /[^a]/i
)";
using cin = ctlark::lark<cin_grammar>;
static_assert(cin::valid);
static_assert(cin::matches<"b">);
static_assert(cin::matches<"Z">);
static_assert(!cin::matches<"a">);
static_assert(!cin::matches<"A">);

// multi-line content and comments in the grammar text itself
static constexpr ctll::fixed_string commented_grammar = R"(
// a grammar with comments
start: word          // trailing comment
     | word word     // two words

word: /[a-z]+/       // the word rule
%ignore " "
)";
static_assert(ctlark::grammar_valid<commented_grammar>);
static_assert(ctlark::is_valid<commented_grammar, "one two">);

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
using json = ctlark::lark<json_grammar>;
static_assert(json::valid);

constexpr auto jdoc =
    json::parse<R"({"name": "ctlark", "tags": ["fast", true], "n": -42.5})",
                "value">();
static_assert(jdoc.data() == "dict");
static_assert(jdoc.count<"pair">() == 3);
static_assert(jdoc.child<0>().child<0>().value() == R"("name")");
static_assert(jdoc.child<1>().child<1>().data() == "list");
static_assert(jdoc.child<1>().child<1>().child<1>().data() == "true");
static_assert(jdoc.child<2>().child<1>().child<0>().value() == "-42.5");
static_assert(json::matches<"[]", "value">);
static_assert(json::matches<"[1, [2, {}], \"x\"]", "value">);
static_assert(!json::matches<"[1,]", "value">);
static_assert(!json::matches<"{1: 2}", "value">);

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
using ctxp = ctlark::lark<ctx_grammar>;
static_assert(ctxp::valid);
constexpr auto ctx = ctxp::parse<"true: false flag: true other: name">();
static_assert(ctx.child_count() == 3);
static_assert(ctx.child<0>().child<0>().type() == "NAME");
static_assert(ctx.child<0>().child<0>().value() == "true"); // key: a NAME
static_assert(ctx.child<0>().child<1>().data() == "no");    // value: keyword
static_assert(ctx.child<1>().child<1>().data() == "yes");
static_assert(ctx.child<2>().child<1>().data() == "ref");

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
using xmlish = ctlark::lark<xmlish_grammar>;
static_assert(xmlish::valid);
constexpr auto xdoc =
    xmlish::parse<R"(<a x="1" y="2">hello <b>world</b></a>)">();
static_assert(xdoc.data() == "element");
static_assert(xdoc.count<"attr">() == 2);
static_assert(xdoc.get<"attr">().child<0>().value() == "x");
static_assert(xdoc.child<0>().type() == "TAG_OPEN");
static_assert(xdoc.child<3>().type() == "TEXT");
static_assert(xdoc.child<3>().value() == "hello "); // space kept
static_assert(xdoc.child<4>().data() == "element"); // nested <b>
static_assert(xdoc.child<4>().child<0>().value() == "<b");
static_assert(!xmlish::matches<R"(<a x=1></a>)">); // unquoted attr
static_assert(!xmlish::matches<R"(<a>text)">);     // unclosed

// ---------------------------------------------------------------------------
// diagnostics: error_info, error_message, grammar_error_info
// ---------------------------------------------------------------------------

// a successful parse reports nothing
static_assert(ctlark::error_info<hello_grammar, "Hello, World!">().ok());
static_assert(ctlark::error_info<hello_grammar, "Hello, World!">().kind ==
              ctlark::error_kind::none);
static_assert(ctlark::error_message<hello_grammar, "Hello, World!">() == "");

// a lexical error knows its kind, offset, line, column and what was
// expected instead ('?' matches nothing where "!" should be)
constexpr auto lex_err = ctlark::error_info<hello_grammar, "Hello, W0rld?">();
static_assert(!lex_err.ok());
static_assert(lex_err.kind == ctlark::error_kind::lex);
static_assert(lex_err.position == 12);
static_assert(lex_err.line == 1 && lex_err.column == 13);
static_assert(lex_err.expected_count == 1 && lex_err.expected[0] == "!");
static_assert(ctlark::to_string(lex_err.kind) == "lexical error");

// exhausted input is a syntax error pointing one past the input
constexpr auto eof_err = ctlark::error_info<hello_grammar, "Hello">();
static_assert(eof_err.kind == ctlark::error_kind::parse);
static_assert(eof_err.position == 5 && eof_err.line == 1 &&
              eof_err.column == 6);
static_assert(eof_err.expected_count == 1 && eof_err.expected[0] == ",");

// the rendered message: location, source snippet with a caret, and the
// expected terminals (anonymous literals quoted, named terminals named)
static_assert(
    ctlark::error_message<hello_grammar, "Hello">() ==
    "ctlark: syntax error at line 1, column 6: unexpected end of input\n"
    "  Hello\n"
    "       ^\n"
    "expected: ','");
static_assert(
    ctlark::error_message<hello_grammar, "Hello, W0rld?">() ==
    "ctlark: lexical error at line 1, column 13: no expected terminal matches\n"
    "  Hello, W0rld?\n"
    "              ^\n"
    "expected: '!'");
static_assert(
    ctlark::error_message<hello_grammar, "">() ==
    "ctlark: syntax error at line 1, column 1: unexpected end of input\n"
    "  \n"
    "  ^\n"
    "expected: WORD");

// positions are line/column aware across multi-line input
constexpr auto ml_err =
    ctlark::error_info<json_grammar, "[1,\n 2,]", "value">();
static_assert(ml_err.kind == ctlark::error_kind::lex);
static_assert(ml_err.position == 7 && ml_err.line == 2 && ml_err.column == 4);
static_assert(ml_err.expected_count == 7 && ml_err.expected_total == 7);
static_assert(ml_err.expected[0] == "ESCAPED_STRING" &&
              ml_err.expected[6] == "{");
static_assert(
    ctlark::error_message<json_grammar, "[1,\n 2,]", "value">() ==
    "ctlark: lexical error at line 2, column 4: no expected terminal matches\n"
    "   2,]\n"
    "     ^\n"
    "expected: ESCAPED_STRING, SIGNED_NUMBER, 'true', 'false', 'null', '[', "
    "'{'");

// grammar failures flow through the same queries
static_assert(ctlark::error_info<bad_undefined, "x">().kind ==
              ctlark::error_kind::bad_grammar);
static_assert(ctlark::error_message<bad_undefined, "x">() ==
              "ctlark: reference to an undefined rule 'missing'");
static_assert(ctlark::error_info<other_start_g, "x">().kind ==
              ctlark::error_kind::no_start_rule);
static_assert(ctlark::error_message<other_start_g, "x">() ==
              "ctlark: the start rule 'start' is not defined in the grammar");

// grammar_error_info gives the line and column IN THE GRAMMAR TEXT for
// Lark syntax errors (bad_string is `start: "a` with no closing quote)
constexpr auto gtxt_err = ctlark::grammar_error_info<bad_string>();
static_assert(gtxt_err.kind == ctlark::error_kind::bad_grammar_text);
static_assert(gtxt_err.position == 9 && gtxt_err.line == 1 &&
              gtxt_err.column == 10);
static_assert(ctlark::grammar_error_info<bad_undefined>().kind ==
              ctlark::error_kind::bad_grammar);
static_assert(ctlark::grammar_error_info<hello_grammar>().ok());

// interpolated grammar diagnostics name the offending symbol
static_assert(ctlark::grammar_error<bad_dup>() ==
              "ctlark: duplicate rule definition 'a'");

// ---------------------------------------------------------------------------
// debugging: traced_parse, dump_tokens, dump_grammar
// ---------------------------------------------------------------------------

// traced_parse reruns the parse with a recording log; the same call
// also runs at runtime for stepping through under a debugger
constexpr auto traced_ok =
    ctlark::debug::traced_parse<hello_grammar, "Hello, World!">();
static_assert(traced_ok.ok);
static_assert(traced_ok.error.ok());
static_assert(traced_ok.log.events > 0 && !traced_ok.log.truncated);

constexpr auto traced_bad =
    ctlark::debug::traced_parse<hello_grammar, "Hello, W0rld?">();
static_assert(!traced_bad.ok);
static_assert(traced_bad.error.kind == ctlark::error_kind::lex);
static_assert(traced_bad.error.line == 1 && traced_bad.error.column == 13);
static_assert(
    traced_bad.log.view().find("lex: token (offset, length) WORD 0 5") !=
    std::string_view::npos);
static_assert(
    traced_bad.log.view().find("lex: no terminal matches (offset) 12") !=
    std::string_view::npos);

// dump_tokens shows what the contextual lexer produced (and where it
// stopped, on a failing input)
static_assert(ctlark::debug::dump_tokens<hello_grammar, "Hello, World!">() ==
              "WORD 'Hello' @0..5\n"
              "COMMA ',' @5..6\n"
              "WORD 'World' @7..12\n"
              "BANG '!' @12..13\n");
static_assert(ctlark::debug::dump_tokens<hello_grammar, "Hello, W0rld?">() ==
              "WORD 'Hello' @0..5\n"
              "COMMA ',' @5..6\n"
              "WORD 'W0rld' @7..12\n"
              "! lexical error at offset 12\n");

// dump_grammar shows the lowered tables the Earley parser actually runs
static_assert(ctlark::debug::dump_grammar<hello_grammar>() ==
              "terminal WORD\n"
              "terminal __anon_0 ' ' %ignore\n"
              "terminal COMMA ','\n"
              "terminal BANG '!'\n"
              "start: WORD COMMA WORD BANG\n");

// ---------------------------------------------------------------------------
// repr escaping
// ---------------------------------------------------------------------------

static constexpr ctll::fixed_string quote_grammar = R"(
start: S
S: /'[^']*'/
)";
constexpr auto quoted = ctlark::parse<quote_grammar, "'x'">();
static_assert(quoted.repr() == R"x(Tree(start, [Token(S, '\'x\'')]))x");

int main() {
  // the runtime face of the debugging tools: parse a runtime string
  // against the compile-time tables
  const auto rt = ctlark::debug::parse_runtime<hello_grammar>("Ahoy, Sailor!");
  if (!rt.ok || rt.tokens.size() != 4 || rt.tokens[2].value != "Sailor" ||
      rt.tokens[2].offset != 6) {
    return 1;
  }
  const auto bad = ctlark::debug::parse_runtime<hello_grammar>("Ahoy Sailor!");
  if (bad.ok || bad.error.kind != ctlark::error_kind::lex ||
      bad.error.column != 6 || bad.error.expected_count != 1 ||
      bad.error.expected[0] != ",") {
    return 1;
  }
  return hello.repr().size() > 0 ? 0 : 1;
}

#else

int main() { return 0; }

#endif
