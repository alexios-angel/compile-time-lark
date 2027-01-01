// Which grammars have tables for a fast parser, and how many states that takes.
#include "check.hpp"
#include <ctparsing.hpp>
#include <ctparsing/automaton_memory.hpp>

namespace {

using namespace ctparsing::detail;

// Fixed grammars

constexpr int find_start(const grammar_view &g) {
  const int start = g.find_rule("start");
  return start == none ? g.find_rule("_start") : start;
}
template <CTPARSING_STRING_INPUT grammar>
inline constexpr int start_of = find_start(grammar_def<grammar>::view);
template <CTPARSING_STRING_INPUT grammar>
using tables_of = automaton_def<grammar_def<grammar>, start_of<grammar>>;

template <CTPARSING_STRING_INPUT grammar>
inline constexpr int states_of = tables_of<grammar>::counts.parser_count /
                                 tables_of<grammar>::counts.parser_width;

constexpr ctll::fixed_string json = R"x(
?start: value
?value: object | array | string | SIGNED_NUMBER -> number
      | "true" -> true | "false" -> false | "null" -> null
array: "[" [value ("," value)*] "]"
object: "{" [pair ("," pair)*] "}"
pair: string ":" value
string: ESCAPED_STRING
%import common (ESCAPED_STRING, SIGNED_NUMBER, WS)
%ignore WS
)x";
CHECK(states_of<json> == 34); // Python's lark has as many

constexpr ctll::fixed_string calculator = R"x(
?start: sum
?sum: product | sum "+" product -> add | sum "-" product -> sub
?product: atom | product "*" atom -> mul
?atom: /\d+/ -> number | "-" atom -> neg | "(" sum ")"
%ignore " "
)x";
CHECK(states_of<calculator> == 17);

// A token of one rule is only known to be one when the next token comes.
constexpr ctll::fixed_string late = R"(
start: one~2 "b"~2 | "c"
!one: "c"
)";
CHECK(states_of<late> == 8);

constexpr ctll::fixed_string gaps = R"(
start: [["b" | "c" X] "b"~2 Y* | three "a" | Y~2] [X]
three: "z"
X: "x"
Y: "y"
)";
CHECK(states_of<gaps> == 28);

// "abab" looks like the beginning of LONG, and then isn't.
constexpr ctll::fixed_string shorter = R"(
start: (SHORT | LONG | B)+
SHORT: "a"
LONG: /(ab)+c/
B: "b"
)";
CHECK(states_of<shorter> == 9);

// What the fast parser doesn't take

template <CTPARSING_STRING_INPUT grammar>
constexpr automaton_problem problem_of =
    decltype(find_automaton<grammar_def<grammar>, start_of<grammar>>())::made
        .problem;

constexpr ctll::fixed_string two_trees = R"(start: start start | "a")";
CHECK(problem_of<two_trees> == automaton_problem::conflict);
constexpr ctll::fixed_string needs_two_tokens = R"(
start: one "x" "y" | two "x" "z"
one: "a"
two: "a"
)";
CHECK(problem_of<needs_two_tokens> == automaton_problem::conflict);
constexpr ctll::fixed_string looks_ahead = R"(start: /a(?=b)/ "b")";
CHECK(problem_of<looks_ahead> == automaton_problem::irregular);
// Each time that somebody looks at these rules, one more turns out to be empty.
constexpr ctll::fixed_string one_by_one = R"(
start: t s r q p o n m l k j i h g f e d c b a
a: b
b: c
c: d
d: e
e: f
f: g
g: h
h: i
i: j
j: k
k: l
l: m
m: n
n: o
o: p
p: q
q: r
r: s
s: t
t:
)";
CHECK(problem_of<one_by_one> == automaton_problem::hard);
} // namespace
