// The fast parser (shift_reduce.hpp) has to say the same as Earley's.
#include "check.hpp"
#include <cstddef>
#include <ctparsing.hpp>
#include <ctparsing/automaton_memory.hpp>
#include <ctparsing/read_text.hpp>
#include <ctparsing/shift_reduce.hpp>
#include <gtest/gtest.h>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace ctparsing::detail;

/// Whether two parsers have made the same nodes.
constexpr bool are_same(const stored_node *one, const stored_node *other,
                        int count) {
  int i = 0;
  while (i < count && one[i].what == other[i].what &&
         one[i].begin == other[i].begin && one[i].end == other[i].end &&
         (one[i].count == 0 || one[i].first == other[i].first) &&
         one[i].count == other[i].count && one[i].parent == other[i].parent) {
    ++i;
  }
  return i == count;
}

// Fixed grammars and texts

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

template <CTPARSING_STRING_INPUT grammar>
inline constexpr int lexer_states_of = tables_of<grammar>::counts.lexer_count /
                                       tables_of<grammar>::counts.lexer_width;

enum class verdict : std::uint8_t { same, other, given_up };

/// What the fast parser says about a text, compared with the other one.
template <CTPARSING_STRING_INPUT grammar, std::size_t Length>
constexpr verdict ask_both(const char (&text)[Length]) {
  const std::string_view in{text, Length - 1};
  array_memory<Length> slow{};
  const parse_failure failure =
      read_text<grammar_def<grammar>>(slow, in, start_of<grammar>);
  constexpr int size = 2 * static_cast<int>(Length) + 20;
  stacked stack[size]{};
  stored_node kids[size]{};
  stored_node nodes[size]{};
  fixed_room room{{stack, kids, nodes, {size, size, size}}};
  const int count =
      read_fast(tables_of<grammar>::view, grammar_def<grammar>::view, in, room);
  if (failure.kind != perr::nothing) {
    return count == 0 ? verdict::same : verdict::other;
  }
  if (count == 0) {
    return verdict::given_up;
  }
  return count == slow.id + 1 && are_same(nodes, slow.nodes, count)
             ? verdict::same
             : verdict::other;
}
/// Whether both make the same tree of a text, or none.
template <CTPARSING_STRING_INPUT grammar, std::size_t Length>
constexpr bool agree_on(const char (&text)[Length]) {
  return ask_both<grammar>(text) == verdict::same;
}
template <CTPARSING_STRING_INPUT grammar, std::size_t Length>
constexpr bool gives_up_on(const char (&text)[Length]) {
  return ask_both<grammar>(text) == verdict::given_up;
}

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
// Visual Studio can't read a raw string with \" as an argument of a macro.
constexpr char all_of_json[] =
    R"( {"a": [1, -2.5e3, "b\"c"], "d": {}, "e": null} )";
CHECK(agree_on<json>(all_of_json));
CHECK(agree_on<json>("[]"));
CHECK(agree_on<json>("[[[]], [true, false]]"));
CHECK(agree_on<json>("\"\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80\""));
CHECK(agree_on<json>("\"\xC3\""));
CHECK(agree_on<json>(""));
CHECK(agree_on<json>("[1, 2"));
CHECK(agree_on<json>("[1,, 2]"));
CHECK(agree_on<json>("[1] 2"));
CHECK(agree_on<json>("tru"));

constexpr ctll::fixed_string calculator = R"x(
?start: sum
?sum: product | sum "+" product -> add | sum "-" product -> sub
?product: atom | product "*" atom -> mul
?atom: /\d+/ -> number | "-" atom -> neg | "(" sum ")"
%ignore " "
)x";
CHECK(states_of<calculator> == 17);
CHECK(agree_on<calculator>("1 + 2 * 3 - -(4 - 5)"));
CHECK(agree_on<calculator>("((((7))))"));
CHECK(agree_on<calculator>("1 + "));
CHECK(agree_on<calculator>("   "));

// A token of one rule is only known to be one when the next token comes.
constexpr ctll::fixed_string late = R"(
start: one~2 "b"~2 | "c"
!one: "c"
)";
CHECK(states_of<late> == 8);
CHECK(agree_on<late>("c"));
CHECK(agree_on<late>("ccbb"));
CHECK(agree_on<late>("cc"));
// Here others come behind the token that has to go again.
constexpr ctll::fixed_string late_and_more = R"(
start: one~2 "b" | "c" X X
!one: "c"
X: "x"
)";
CHECK(agree_on<late_and_more>("cxx"));
CHECK(agree_on<late_and_more>("ccb"));

constexpr ctll::fixed_string gaps = R"(
start: [["b" | "c" X] "b"~2 Y* | three "a" | Y~2] [X]
three: "z"
X: "x"
Y: "y"
)";
CHECK(states_of<gaps> == 28);
CHECK(agree_on<gaps>(""));
CHECK(agree_on<gaps>("x"));
CHECK(agree_on<gaps>("yyx"));
CHECK(agree_on<gaps>("bb"));
CHECK(agree_on<gaps>("cxbbyy"));
CHECK(agree_on<gaps>("bbbyy"));
CHECK(agree_on<gaps>("za"));

constexpr ctll::fixed_string holes = R"(
start: [X] "a" Y Y [X X] Y
X: "x"
Y: "y"
)";
CHECK(agree_on<holes>("ayyy"));
CHECK(agree_on<holes>("xayyxxy"));
CHECK(agree_on<holes>("xayyxy"));

constexpr ctll::fixed_string nothing = R"(
start: X empty one X
empty:
?one: "a" | "a" "b" | X X | X "b"
X: "x"
%ignore " "
)";
CHECK(agree_on<nothing>("x  a x"));
CHECK(agree_on<nothing>("x ab x"));
CHECK(agree_on<nothing>("x xb x"));
CHECK(agree_on<nothing>("x  xx x"));

// Without a tree of its own, a rule gets one only as the start.
constexpr ctll::fixed_string bare = R"(
_start: "a" | X | X X
X: "x"
)";
CHECK(agree_on<bare>("a"));
CHECK(agree_on<bare>("x"));
CHECK(agree_on<bare>("xx"));
constexpr ctll::fixed_string bare_at_last = R"(
_start: X X | "a"
X: "x"
)";
CHECK(agree_on<bare_at_last>("a"));

// Nobody has to stop at a rule that only hands on what it has read. These two
// do more than that.
constexpr ctll::fixed_string handed_on = R"(
start: _optional one X
_optional: [X] Y
?one: "a" | X
X: "x"
Y: "y"
)";
CHECK(agree_on<handed_on>("yax"));
CHECK(agree_on<handed_on>("xyxx"));

// Each of these rules ends where the next one does, and what follows the last
// one depends on how the text began.
constexpr ctll::fixed_string in_a_circle = R"(
start: one | "<" "<" "<" "<" one ">"
one: "x" two | "x"
two: "y" three | "y"
three: "z" one | "z"
)";
CHECK(agree_on<in_a_circle>("xyz"));
CHECK(agree_on<in_a_circle>("xyzxy"));
CHECK(agree_on<in_a_circle>("xyzx"));
CHECK(agree_on<in_a_circle>("xzy"));
CHECK(agree_on<in_a_circle>("<<<<xy>"));
CHECK(agree_on<in_a_circle>("<<<<xyz>"));
CHECK(agree_on<in_a_circle>("<<<<xyzx>"));

// A space is a token in front of "a", and nothing anywhere else.
constexpr ctll::fixed_string spaces = R"(
start: "b"? (SPACE "a")+
SPACE: " "
%ignore SPACE
)";
CHECK(agree_on<spaces>(" a  a"));
CHECK(agree_on<spaces>(" b a "));
CHECK(agree_on<spaces>("ba"));
// Only the parser cares whether a token is ignored, so the lexer has one state
// for both.
CHECK(lexer_states_of<spaces> == 8);

// "abab" looks like the beginning of LONG, and then isn't.
constexpr ctll::fixed_string shorter = R"(
start: (SHORT | LONG | B)+
SHORT: "a"
LONG: /(ab)+c/
B: "b"
)";
CHECK(states_of<shorter> == 9);
CHECK(agree_on<shorter>("abab"));
CHECK(agree_on<shorter>("ababc"));
CHECK(agree_on<shorter>("aababcb"));

// Where several terminals match, the order of lexer.hpp decides

constexpr ctll::fixed_string first_named = R"(
start: (ONE | OTHER)+
ONE: /a/
OTHER: /[ab]/
)";
CHECK(agree_on<first_named>("ab"));
constexpr ctll::fixed_string first_by_priority = R"(
start: (ONE | OTHER | BOTH)+
ONE: /a/
OTHER.1: /[ab]/
BOTH: /ab+/
)";
CHECK(agree_on<first_by_priority>("abb"));
// The parser wants a SPACE, and a text in quotes would only be ignored.
constexpr ctll::fixed_string first_if_wanted = R"(
start: "a" SPACE "b"
SPACE: /[ ]/
%ignore " "
)";
CHECK(agree_on<first_if_wanted>("a b"));
CHECK(agree_on<first_if_wanted>("a  b "));
// In a regex the first alternative wins, as in Python.
constexpr ctll::fixed_string first_alternative = R"(
start: ONE "b"?
ONE: /a|ab/
)";
CHECK(agree_on<first_alternative>("ab"));
CHECK(agree_on<first_alternative>("a"));

// A loop that is lazy, a look at the character before, and rounds that may be
// empty
constexpr ctll::fixed_string patterns = R"x(
start: (STRING | TAG | ROUNDS)+
STRING: /".*?(?<!\\)(\\\\)*?"/
TAG: /<.+?(?<=[a-z])>/
ROUNDS: /(a?b?)*c(d*)+?e/
%ignore " "
)x";
constexpr char escapes[] = R"("a\"b" "c\\" "d" "e\\\"f")";
constexpr char no_end[] = R"("a\")";
CHECK(agree_on<patterns>(escapes));
CHECK(agree_on<patterns>(no_end));
CHECK(agree_on<patterns>("<a1> <b> <c>"));
CHECK(agree_on<patterns>("<a1>"));
CHECK(agree_on<patterns>("abbace cdde ce"));
CHECK(agree_on<patterns>("abd"));

constexpr ctll::fixed_string names = R"(
start: ("if" name | name)*
name: /[^\W\d]\w*/
%ignore /\s+/
)";
CHECK(agree_on<names>("if iffy \xC3\xA9t\xC3\xA9 if x1 \xCE\xB1\xCE\xB2"));
CHECK(agree_on<names>("if \xE2\x82\xAC"));
CHECK(agree_on<names>(""));

// Nobody knows which of the two alternatives it is before the end, and nobody
// has to know.
constexpr ctll::fixed_string tags = R"x(
start: "<" attr* "/>" | "<" attr* ">" (start | TEXT)* "</>"
attr: NAME "=" NAME
NAME: /\w+/
TEXT: /[^<]+/
%ignore " "
)x";
CHECK(states_of<tags> == 23);
CHECK(agree_on<tags>("<a=b c=d/>"));
CHECK(agree_on<tags>("<a=b c=d>e<f=g></></>"));
CHECK(agree_on<tags>("<></>"));
CHECK(agree_on<tags>("<a=b"));

// Where one token isn't enough to know how to go on, the fast parser gives up

constexpr ctll::fixed_string two_trees = R"(start: start start | "a")";
CHECK(agree_on<two_trees>("aa"));
CHECK(gives_up_on<two_trees>("aaa"));
constexpr ctll::fixed_string needs_two_tokens = R"(
start: one "x" "y" | two "x" "z"
one: "a"
two: "a"
)";
CHECK(gives_up_on<needs_two_tokens>("axy"));
CHECK(agree_on<needs_two_tokens>("ax"));
// A space behind a key belongs to the pair, or to what comes next.
constexpr ctll::fixed_string pairs = R"x(
start: "{" pair (_SPACE? "," _SPACE? pair)* _SPACE? "}"
pair: KEY _SPACE? (":" _SPACE? KEY?)?
KEY: /\w+/
_SPACE: " "
)x";
CHECK(agree_on<pairs>("{a:b, c:,d}"));
CHECK(agree_on<pairs>("{a:b,, c}"));
CHECK(gives_up_on<pairs>("{a :b}"));

// All tokens begin in one row of the lexer, unless two states of the parser
// want other ones that begin the same

template <CTPARSING_STRING_INPUT grammar>
constexpr bool has_one_first_row = tables_of<grammar>::counts.first_row != none;

CHECK(has_one_first_row<json>);
constexpr ctll::fixed_string in_turn = R"(
start: A B
A: "a"
B: "b"
%ignore " "
)";
CHECK(has_one_first_row<in_turn>);
CHECK(agree_on<in_turn>(" a b "));
CHECK(agree_on<in_turn>("ba"));
CHECK(agree_on<in_turn>("aab"));
CHECK(agree_on<in_turn>("abb"));
constexpr ctll::fixed_string one_and_all = R"(
start: ONE ALL
ONE: "a"
ALL: /a+/
)";
CHECK(!has_one_first_row<one_and_all>);
CHECK(agree_on<one_and_all>("aaa"));
CHECK(agree_on<one_and_all>("a"));

// With exactly enough memory it makes the tree, and with one element less it
// says so. While compiling, nobody can use more than there is.

template <CTPARSING_STRING_INPUT grammar, int Stacked, int Kids, int Nodes,
          std::size_t Length>
constexpr int read_within(const char (&text)[Length]) {
  stacked stack[Stacked]{};
  stored_node kids[Kids]{};
  stored_node nodes[Nodes]{};
  fixed_room room{{stack, kids, nodes, {Stacked, Kids, Nodes}}};
  return read_fast(tables_of<grammar>::view, grammar_def<grammar>::view,
                   {text, Length - 1}, room);
}

constexpr ctll::fixed_string all_kinds = R"(
start: X X empty [Y Y]
empty:
X: "x"
Y: "y"
)";
CHECK(read_within<all_kinds, 4, 6, 6>("xx") == 6);
CHECK(read_within<all_kinds, 3, 6, 6>("xx") == none);
CHECK(read_within<all_kinds, 2, 6, 6>("xx") == none);
CHECK(read_within<all_kinds, 1, 6, 6>("xx") == none);
CHECK(read_within<all_kinds, 4, 5, 6>("xx") == none);
CHECK(read_within<all_kinds, 4, 4, 6>("xx") == none);
CHECK(read_within<all_kinds, 4, 3, 6>("xx") == none);
CHECK(read_within<all_kinds, 4, 2, 6>("xx") == none);
CHECK(read_within<all_kinds, 4, 1, 6>("xx") == none);
CHECK(read_within<all_kinds, 4, 6, 5>("xx") == none);
CHECK(read_within<all_kinds, 4, 6, 2>("xx") == none);
CHECK(read_within<all_kinds, 4, 6, 1>("xx") == none);

// What the fast parser doesn't take

template <CTPARSING_STRING_INPUT grammar>
constexpr automaton_problem problem_of = tables_of<grammar>::problem;

constexpr ctll::fixed_string looks_ahead = R"(start: /a(?=b)/ "b")";
CHECK(problem_of<looks_ahead> == automaton_problem::irregular);
// A parser could make a b of an a and an a of a b for ever.
constexpr ctll::fixed_string circle = R"(
start: a "x" | b "y"
a: b
b: a | "b"
)";
CHECK(problem_of<circle> == automaton_problem::endless);
// And here it could begin with one more `empty` each time.
constexpr ctll::fixed_string nothing_first = R"(
start: empty start "x" | "y"
empty:
)";
CHECK(problem_of<nothing_first> == automaton_problem::endless);
// This begins with something that can be empty, too, but only once.
constexpr ctll::fixed_string nothing_once = R"(
start: line (_NEW line)*
line: [KEY _SPACE? [VALUE]] _SPACE?
KEY: "k"
VALUE: "v"
_SPACE: " "
_NEW: "n"
)";
CHECK(problem_of<nothing_once> == automaton_problem::nothing);
CHECK(agree_on<nothing_once>("nkvnk vn"));
CHECK(gives_up_on<nothing_once>("k "));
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

// Random grammars and texts

constexpr std::size_t longest = 400;
constexpr automaton_sizes sizes{
    700,    1400, 400,  2000, 8000, 2000,  12000,  30000,
    150000, 1000, 8000, 2000, 8000, 30000, 0xFFFF,
};
constexpr automaton_counts most = most_of(sizes);

class writer {
public:
  explicit writer(unsigned seed) : random_(seed) {}

  int below(int count) {
    return static_cast<int>(random_() % static_cast<unsigned>(count));
  }

  std::string grammar() {
    std::string text;
    for (int i = 0; i < rule_count; ++i) {
      static const char *const marks[] = {"", "", "", "?", "!"};
      text += std::string(marks[below(5)]) + names[i] + ": " +
              alternatives(2, true) + "\n";
    }
    text += "X: \"x\"\nY: /y+/\nZ: /[xz]/\n";
    return text + (below(2) == 0 ? "%ignore \" \"\n" : "");
  }

  /// A text that a rule takes, if nobody changes it.
  std::string text(const grammar_view &g, int start) {
    std::string made;
    left_ = 40;
    add(g, start, made);
    for (int i = below(4); i == 1 || i == 2; i = below(4)) {
      const auto at =
          static_cast<std::size_t>(below(static_cast<int>(made.size()) + 1));
      if (i == 1 && at < made.size()) {
        made.erase(at, 1);
      } else {
        made.insert(at, 1, "abcxyz "[below(7)]);
      }
    }
    return made;
  }

private:
  static constexpr int rule_count = 4;
  static constexpr const char *names[rule_count] = {"start", "one", "_two",
                                                    "three"};
  std::mt19937 random_;
  int left_ = 0;

  std::string alternatives(int depth, bool has_names) {
    std::string all;
    for (int i = below(3); i >= 0; --i) {
      for (int k = below(7) == 0 ? 0 : 1 + below(3); k > 0; --k) {
        all += term(depth) + " ";
      }
      all += has_names && below(5) == 0 ? "-> named " : "";
      all += i > 0 ? "| " : "";
    }
    return all;
  }
  std::string term(int depth) {
    static const char *const counts[] = {"",  "",  "",   "",     "?",
                                         "*", "+", "~2", "~1..2"};
    const int which = below(depth > 0 ? 13 : 10);
    if (which == 12) {
      return "[" + alternatives(depth - 1, false) + "]";
    }
    const std::string one = which < 3 ? std::string("\"") + "abc"[which] + "\""
                            : which < 6 ? std::string(1, "XYZ"[which - 3])
                            : which < 10
                                ? names[which - 6]
                                : "(" + alternatives(depth - 1, false) + ")";
    return one + counts[below(9)];
  }

  void add(const grammar_view &g, int symbol, std::string &made) {
    if (g.syms[symbol].terminal) {
      const std::string_view name = g.name_of(symbol);
      made += name == "Y"
                  ? std::string(static_cast<std::size_t>(1 + below(2)), 'y')
              : name == "Z" ? std::string(1, "xz"[below(2)])
                            : std::string(g.pool_view(g.syms[symbol].lit_off,
                                                      g.syms[symbol].lit_len));
      made += below(6) == 0 ? " " : "";
      return;
    }
    std::vector<int> all;
    for (int p = g.syms[symbol].first_prod; p != 0; p = g.prods[p - 1].next) {
      all.push_back(p - 1);
    }
    if (--left_ < 0) {
      return; // this leaves something out, which is a mistake like any other
    }
    const cprod &one = g.prods[all[static_cast<std::size_t>(
        below(static_cast<int>(all.size())))]];
    for (int i = 0; i < one.rhs_len; ++i) {
      add(g, g.rhs_pool[one.rhs_off + i], made);
    }
  }
};

struct tally {
  int grammars = 0;
  int automatons = 0;
  int too_large = 0;
  int endless = 0;
  int texts = 0;
  int trees = 0;
  int given_up = 0; ///< although there is a tree
};

/// Reads a text with both parsers. The fast one may give up too early: a state
/// stands for several places in a grammar, so it can take a token that would
/// only be right at another one.
void compare(const automaton_view &a, const grammar_view &g, int start,
             const std::string &text, tally &all) {
  heap_array<stored_node> slow{};
  const parse_failure failure = parse_on_heap(slow, g, text, start);
  ASSERT_NE(failure.kind, perr::overflow);
  constexpr int size = 4000;
  std::vector<stacked> stack(size);
  std::vector<stored_node> kids(size);
  std::vector<stored_node> nodes(size);
  fixed_room room{
      {stack.data(), kids.data(), nodes.data(), {size, size, size}}};
  const int count = read_fast(a, g, text, room);
  ASSERT_NE(count, none);
  growing_room more{1};
  ASSERT_EQ(read_fast(a, g, text, more), count) << text;
  ASSERT_TRUE(count == 0 || are_same(more.nodes, nodes.data(), count)) << text;
  ++all.texts;
  all.given_up += count == 0 && failure.kind == perr::nothing ? 1 : 0;
  if (count > 0) {
    ++all.trees;
    ASSERT_EQ(failure.kind, perr::nothing) << text;
    ASSERT_EQ(static_cast<std::size_t>(count), slow.size()) << text;
    ASSERT_TRUE(are_same(nodes.data(), slow.data(), count)) << text;
  }
}

/// Compares both parsers with a random grammar. Those that leave a choice open
/// are counted apart, because there the fast parser often gives up.
void try_grammar(unsigned seed, tally &sure, tally &open) {
  writer random{seed};
  const std::string text = random.grammar();
  if (text.size() > longest) {
    return;
  }
  SCOPED_TRACE(text);
  const auto made = std::make_unique<made_grammar<limits_for<longest>>>(
      compile_tables<longest>(text));
  if (!made->ok) {
    return;
  }
  ++sure.grammars;
  const grammar_view g = made->view();
  const int start = g.find_rule("start");
  const auto memory = std::make_unique<automaton_memory<sizes>>();
  const auto tables = std::make_unique<automaton_tables<most>>();
  automaton_maker maker{room_of(*memory, *tables), g};
  maker.make(start);
  ASSERT_NE(maker.problem, automaton_problem::irregular);
  if (maker.problem != automaton_problem::nothing) {
    sure.too_large += maker.problem == automaton_problem::overflow ? 1 : 0;
    sure.endless += maker.problem == automaton_problem::endless ? 1 : 0;
    return;
  }
  tally &all = maker.has_choice ? open : sure;
  ++all.automatons;
  tables->counts = maker.counts();
  tables->wide = maker.lexer.classes.wide;
  for (int i = 0; i < 20 && !testing::Test::HasFatalFailure(); ++i) {
    compare(tables->view(), g, start, random.text(g, start), all);
  }
}

} // namespace

constexpr ctll::fixed_string anything = R"(
start: LINE | LINE "\n" ALL
LINE: /[^\n]+/
ALL: /(.|\n)+/
)";

constexpr ctll::fixed_string words = R"(
start: NAME+
NAME: /\w+/
%ignore " "
)";
constexpr ctll::fixed_string six_rows = R"(
start: (/a+/ | /[bc]+/ | /[d-f]+/ | /[g-k]+/ | /[lm]+/ | /[n-z]+/)+
)";

/// Compares both parsers with a grammar that the compiler has read.
template <CTPARSING_STRING_INPUT grammar>
void compare(const std::string &text, tally &all) {
  compare(tables_of<grammar>::view, grammar_def<grammar>::view,
          start_of<grammar>, text, all);
}

// A program that runs goes over many bytes at once.
TEST(Automaton, StopsInLongRowsWhereEarleyStops) {
  tally all{};
  for (const char byte : {'\n', '\0', 'a', '\x7F', '\x80', '\xFF'}) {
    for (std::size_t at = 0; at < 130; ++at) {
      std::string text(200, 'x');
      text[at] = byte;
      compare<anything>(text, all);
      text[150] = '\n';
      compare<anything>(text, all);
    }
  }
  EXPECT_EQ(all.texts, 1560);
  EXPECT_GT(all.trees, 1000);
  EXPECT_EQ(all.given_up, 0);
}

// Only the first byte of a letter says that it is one beyond ASCII. Whether the
// word goes on with it is another question.
TEST(Automaton, GoesOnBehindLettersBeyondAscii) {
  tally all{};
  for (const char *const letter : {"\xC3\xA9", "\xCE\xB1", "\xE2\x82\xAC"}) {
    for (std::size_t at = 0; at < 130; ++at) {
      compare<words>(std::string(200, 'x').insert(at, letter), all);
    }
  }
  EXPECT_EQ(all.texts, 390);
  EXPECT_EQ(all.trees, 260); // The last one of them is no letter.
}

TEST(Automaton, KnowsEachKindOfRow) {
  tally all{};
  std::string text;
  for (const char letter : {'a', 'b', 'd', 'g', 'l', 'n', 'c', 'a', 'z', 'm'}) {
    text += std::string(50, letter);
    compare<six_rows>(text, all);
  }
  EXPECT_EQ(all.trees, 10);
}

// Nodes that wait for the end of a list move when there is no more room for
// them.
TEST(Automaton, TakesMoreMemoryInTheMiddle) {
  tally all{};
  std::string text = "[";
  for (int i = 0; i < 300; ++i) {
    text += i % 7 == 0 ? "[2, 3], " : "1, ";
  }
  compare<json>(text + "4]", all);
  compare<json>(text + std::string(300, '[') + std::string(301, ']'), all);
  EXPECT_EQ(all.trees, 2);
}

// --gtest_random_seed=1 and so on try other grammars.
TEST(Automaton, SaysWhatEarleySays) {
  tally sure{};
  tally open{};
  const auto first = static_cast<unsigned>(GTEST_FLAG_GET(random_seed)) * 1000;
  for (unsigned i = 0; i < 1000 && !HasFatalFailure(); ++i) {
    try_grammar(first + i, sure, open);
  }
  std::cout << sure.grammars << " grammars, " << sure.too_large
            << " of them too large and " << sure.endless << " endless\n";
  for (const tally &all : {sure, open}) {
    std::cout << all.automatons << " automatons, " << all.texts << " texts, "
              << all.trees << " trees, " << all.given_up << " given up\n";
  }
  EXPECT_LT(sure.too_large * 20, sure.grammars);
  EXPECT_GT(sure.automatons, 50);
  EXPECT_GT(open.automatons, 50);
  EXPECT_GT(sure.trees, 500);
  EXPECT_GT(open.trees, 100);
  EXPECT_LT(sure.given_up * 1000, sure.trees);
}
