// The tables of large grammars, which a program makes when it first reads a
// text.
#include <algorithm>
#include <ctparsing.hpp>
#include <ctparsing/late_automaton.hpp>
#include <gtest/gtest.h>
#include <string>
#include <string_view>

using namespace ctparsing::detail;

namespace {

template <CTPARSING_STRING_INPUT grammar>
inline constexpr int start_of = grammar_def<grammar>::view.find_rule("start");
template <CTPARSING_STRING_INPUT grammar> const automaton_view *tables_of() {
  return find_tables<grammar_def<grammar>, start_of<grammar>>();
}
template <CTPARSING_STRING_INPUT grammar>
constexpr bool has_late_tables =
    is_late<grammar_def<grammar>, start_of<grammar>>();

// A small language

constexpr ctll::fixed_string language = R"x(
start: (function | struct | constant)*
struct: "struct" NAME "{" [field ("," field)* ","?] "}"
field: NAME ":" type
constant: "const" NAME ":" type "=" _expression ";"
function: "fn" NAME "(" [field ("," field)*] ")" ["->" type] block
type: NAME ["<" type ("," type)* ">"] | "[" type "]" -> list_type
    | "&" type -> reference | "fn" "(" [type ("," type)*] ")" "->" type -> function_type
block: "{" _statement* "}"
_statement: let | assign | return | while | for | if | break | continue | match | _expression ";" | block
let: "let" [mutable] NAME [":" type] "=" _expression ";"
mutable: "mut"
assign: _expression ("=" | "+=" | "-=" | "*=" | "/=") _expression ";"
return: "return" _expression? ";"
while: "while" _expression block
for: "for" NAME "in" _expression block
if: "if" _expression block ("else" "if" _expression block)* ["else" block]
break: "break" ";"
continue: "continue" ";"
match: "match" _expression "{" (pattern "=>" block)* "}"
pattern: NUMBER | STRING | "_" -> anything | NAME "(" [pattern ("," pattern)*] ")"
_expression: or
?or: and ("or" and)*
?and: not ("and" not)*
?not: "not" not | comparison
?comparison: sum (("==" | "!=" | "<" | "<=" | ">" | ">=") sum)*
?sum: product (("+" | "-") product)*
?product: unary (("*" | "/" | "%") unary)*
?unary: "-" unary -> minus | postfix
?postfix: postfix "(" [_expression ("," _expression)*] ")" -> call
        | postfix "." NAME -> member | postfix "[" _expression "]" -> index | atom
?atom: NUMBER | STRING | NAME | "true" -> true | "false" -> false | "(" _expression ")"
     | "[" [_expression ("," _expression)*] "]" -> list
NAME: /[a-zA-Z]\w*/
NUMBER: /\d+(\.\d+)?/
STRING: /"([^"\\\n]|\\.)*"/
COMMENT: /\/\/[^\n]*/
%ignore COMMENT
%ignore /\s+/
)x";
constexpr ctparsing::lark<language> language_parser;

const std::string program = R"x(
// Finds the largest number.
struct pair { left: number, right: list<number>, }
const most: number = 100;
fn largest(all: [number], start: number) -> number {
  let mut best = start;
  for one in all {
    if one > best and not (one == most) { best = one; }
    else if one < 0 { continue; }
    else { best += -1 * (one - 2) % 3; }
  }
  while true { break; }
  match best { 1 => { return 1; } some(_, "x") => { } }
  return best;
}
fn main() { print(largest([1, 2.5, all[3].right], 0), "done \"now\""); { } }
)x";

} // namespace

static_assert(has_late_tables<language>);

TEST(LateAutomaton, ReadsAProgram) {
  const automaton_view *const tables = tables_of<language>();
  ASSERT_NE(tables, nullptr);
  EXPECT_EQ(tables_of<language>(), tables);

  const grammar_view &g = grammar_def<language>::view;
  heap_tree fast{&g, tree_text{program}};
  ASSERT_TRUE(read_with_tables(fast, *tables));
  heap_array<stored_node> slow{};
  ASSERT_EQ(parse_on_heap(slow, g, program, start_of<language>).kind,
            perr::nothing);
  ASSERT_EQ(fast.nodes.size(), slow.size());
  const auto is_same = [](const stored_node &a, const stored_node &b) {
    return a.what == b.what && a.begin == b.begin && a.end == b.end &&
           a.count == b.count && (a.count == 0 || a.first == b.first) &&
           a.parent == b.parent;
  };
  EXPECT_TRUE(std::equal(slow.data(), slow.data() + slow.size(),
                         fast.nodes.data(), is_same));
}

TEST(LateAutomaton, LetsTheOtherParserWordTheError) {
  EXPECT_EQ(language_parser.parse(program).children().size(), 4U);
  const auto made =
      language_parser.try_parse(std::string{"fn main() { let = 1; }"});
  ASSERT_FALSE(made);
  EXPECT_EQ(made.error().column, 17U);
}

// The same tables, whoever makes them

constexpr ctll::fixed_string json = R"x(
?start: object | array | string | SIGNED_NUMBER -> number
      | "true" -> true | "false" -> false | "null" -> null
array: "[" [start ("," start)*] "]"
object: "{" [pair ("," pair)*] "}"
pair: string ":" start
string: ESCAPED_STRING
%import common (ESCAPED_STRING, SIGNED_NUMBER, WS)
%ignore WS
)x";
constexpr ctll::fixed_string letters = R"(
start: (WORD | "if" | "\u20ac" | mark)+
mark: ["!"] "?"
WORD: /[\w\u03b1]+/i
%ignore " "
)";

/// The same for each element of two arrays, which have to be as long.
template <typename T, typename Is>
bool all_are(const T *one, const T *other, int count, Is is_same) {
  return std::equal(one, one + count, other, is_same);
}

template <CTPARSING_STRING_INPUT grammar> void compare() {
  using compiled = automaton_def<grammar_def<grammar>, start_of<grammar>>;
  ASSERT_FALSE((has_late_tables<grammar>));
  ASSERT_EQ(tables_of<grammar>(), &compiled::view);
  const automaton_view &one = compiled::view;
  static const automaton_view *const made = // nobody deletes them
      make_late_tables<grammar_def<grammar>, start_of<grammar>>();
  ASSERT_NE(made, nullptr);
  const automaton_view &other = *made;
  const automaton_counts &counts = compiled::counts;
  EXPECT_EQ(one.lexer_width, other.lexer_width);
  EXPECT_EQ(one.parser_width, other.parser_width);
  EXPECT_EQ(one.end_of_text, other.end_of_text);
  EXPECT_TRUE(
      std::equal(one.lexer, one.lexer + counts.lexer_count, other.lexer));
  EXPECT_TRUE(all_are(one.parser, other.parser, counts.parser_count,
                      [](const parser_cell &a, const parser_cell &b) {
                        return a.to == b.to && a.then == b.then;
                      }));
  EXPECT_TRUE(all_are(one.gaps, other.gaps, counts.gap_count,
                      [](const lr_gap &a, const lr_gap &b) {
                        return a.at == b.at && a.nones == b.nones;
                      }));
  EXPECT_TRUE(std::equal(one.terminals, one.terminals + counts.symbol_count,
                         other.terminals));
  EXPECT_TRUE(std::equal(one.first_gap, one.first_gap + counts.reduction_count,
                         other.first_gap));
  EXPECT_TRUE(std::equal(one.column_of, one.column_of + 256, other.column_of));
}

TEST(LateAutomaton, IsTheOneThatTheCompilerMakes) {
  compare<json>();
  compare<letters>();
}

// Small grammars that need much memory

// After an a, each of the next letters doubles the states of the lexer.
constexpr ctll::fixed_string doubles = R"(
start: /(a|b)*a(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)/ "c"
)";
constexpr ctll::fixed_string explodes = R"(
start: /(a|b)*a(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)(a|b)/ "c"
)";

TEST(LateAutomaton, GetsMoreMemoryInAProgram) {
  EXPECT_TRUE((has_late_tables<doubles>));
  EXPECT_NE(tables_of<doubles>(), nullptr);
  EXPECT_TRUE((has_late_tables<explodes>));
  EXPECT_EQ(tables_of<explodes>(), nullptr);

  constexpr ctparsing::lark<doubles> with_tables;
  constexpr ctparsing::lark<explodes> without;
  EXPECT_TRUE(with_tables.try_parse(std::string{"bbabbbbbbc"}));
  EXPECT_FALSE(with_tables.try_parse(std::string{"bbabbbbbc"}));
  EXPECT_TRUE(without.try_parse(std::string{"bbabbbbbbbbbbbbbbc"}));
  EXPECT_FALSE(without.try_parse(std::string{"bbabbbbbbbbbbbbbc"}));
}
