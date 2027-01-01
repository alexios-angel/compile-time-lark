// What ctparsing says about a mistake in a grammar, and where it finds that.
#include "check.hpp"

#include <ctparsing.hpp>

namespace {

/// Whether a grammar is refused for this reason, which begins at this place.
constexpr bool fails(std::string_view grammar, std::size_t line,
                     std::size_t column, std::string_view reason) noexcept {
  const auto tables = ctparsing::detail::compile_tables<48>(grammar);
  const auto place = ctparsing::locate(grammar, tables.text_error_at);
  return !tables.text_ok && place.line == line && place.column == column &&
         tables.text_error == reason;
}

/// The same for what is wrong with a grammar that can be read.
constexpr bool fails(std::string_view grammar,
                     std::string_view reason) noexcept {
  const auto tables = ctparsing::detail::compile_tables<48>(grammar);
  return tables.text_ok && !tables.ok && tables.error_view() == reason;
}

} // namespace

// Whatever has no end is shown where it begins.
CHECK(fails("s: (\"a\"\nt: \"b\"\n", 1, 4, "this is never closed"));
CHECK(fails("s: [\"a\"\n", 1, 4, "this is never closed"));
CHECK(fails("s: (", 1, 4, "this is never closed"));
CHECK(fails("s: \"a\nt: \"b\"\n", 1, 4, "this is never closed"));
CHECK(fails("s: \"a\\\"\n", 1, 4, "this is never closed"));
CHECK(fails("s: \"", 1, 4, "this is never closed"));
CHECK(fails("s: /a\n", 1, 4, "this is never closed"));
CHECK(fails("s: /a\\/\n", 1, 4, "this is never closed"));
CHECK(fails("%import common (INT\n", 1, 16, "this is never closed"));
CHECK(fails("s: /a(b/\n", 1, 6, "this is never closed"));
CHECK(fails("s: /a(?=b(c)/\n", 1, 6, "this is never closed"));
CHECK(fails("s: /a(?#b/\n", 1, 6, "this is never closed"));
CHECK(fails("s: /(a)(?(1)b/\n", 1, 8, "this is never closed"));
CHECK(fails("s: /a(?i/\n", 1, 6, "this is never closed"));
CHECK(fails("s: /a[b/\n", 1, 6, "this is never closed"));
CHECK(fails("s: /a[]/\n", 1, 6, "this is never closed"));
CHECK(fails("s: /a[b-/\n", 1, 6, "this is never closed"));

// Rules and terminals
CHECK(fails(": \"a\"\n", 1, 1, "a name is missing here"));
CHECK(fails("s: \"a\"\n__t: \"a\"\n", 2, 1,
            "names that begin with __ are reserved"));
CHECK(fails("s \"a\"\n", 1, 3, "a : is missing here"));
CHECK(fails("s.x: \"a\"\n", 1, 3, "a number is missing here"));
CHECK(fails("!A: \"a\"\n", 1, 1, "only a rule can have ! or ?"));
CHECK(fails("s: \"a\" $\n", 1, 8, "this fits nowhere"));
CHECK(fails("s: (\"a\"]\n", 1, 8, "this fits nowhere"));
CHECK(fails("s: *\n", 1, 4, "this fits nowhere"));
CHECK(fails("s: \"a\"+?\n", 1, 8, "this fits nowhere"));
CHECK(fails("s: \"a\"?t\n", 1, 7, "a space is missing behind this ?"));
CHECK(fails("s: \"a\" -> B\n", 1, 11,
            "an alias is written like a rule, in lower case"));
CHECK(fails("s: \"a\"~\n", 1, 8, "a number is missing here"));
CHECK(fails("s: \"a\"~3..2\n", 1, 8,
            "this is no range from a lower to a higher number"));
CHECK(fails("s: \"a\"~2000000\n", 1, 8, "this number is too large"));
CHECK(fails("A: \"a\" -> b\n",
            "ctparsing: an alias (->) is only for the alternatives of a rule"));
CHECK(fails("s: t\n", "ctparsing: reference to an undefined rule 't'"));
CHECK(fails("s: T\n", "ctparsing: reference to an undefined terminal 'T'"));
CHECK(fails("s: T\nT: s\n", "ctparsing: rule reference inside a terminal"));
CHECK(fails("s: T\nT: \"a\" T\n", "ctparsing: terminal pattern too deep "
                                  "(recursive terminals are not supported)"));
CHECK(fails("s: T\nT: \"a\"*\n",
            "ctparsing: the empty text matches the terminal 'T'"));

// Statements
CHECK(fails("%declare A\n", 1, 1, "only %ignore and %import are supported"));
CHECK(fails("%import\n", 1, 8, "a space is missing behind %import"));
CHECK(fails("%import common.INT ->\n", 1, 22, "a name is missing here"));
CHECK(fails("%import common.INT INT\n", 1, 20, "the line has to end here"));
CHECK(fails("%import other.INT\n",
            "ctparsing: %import supports only common.<NAME>"));
CHECK(fails("%import common.SOME\n",
            "ctparsing: %import: not a supported common.* terminal 'SOME'"));

// Texts
CHECK(fails("s: \"\"\n", 1, 4, "a text can't be empty"));
CHECK(fails("s: \"a\"..\n", 1, 9, "a \" is missing here"));
CHECK(fails("s: \"b\"..\"a\"\n", 1, 4,
            "this is no range from a lower to a higher character"));
CHECK(fails("s: \"a\\x1\"\n", 1, 6, "this is not the number of a character"));

// Regexes. An escape before the mistake counts with all of its characters.
CHECK(fails("s: /a/l\n", 1, 7, "Python takes the flag l only for bytes"));
CHECK(fails("s: /a\nb/\n", 1, 4,
            "only a regex with the flag x can have more than one line"));
CHECK(fails("s: /a)/\n", 1, 6, "this ) has no ("));
CHECK(fails("s: /\\x41*+*/\n", 1, 11, "there is nothing to repeat here"));
CHECK(fails("s: /\\n|{2}/\n", 1, 8, "there is nothing to repeat here"));
CHECK(fails("s: /^?/\n", 1, 6, "there is nothing to repeat here"));
CHECK(fails("s: /a{3,2}/\n", 1, 6,
            "the second number is less than the first one"));
CHECK(fails("s: /a\\q/\n", 1, 6, "there is no such escape"));
CHECK(fails("s: /a\\777/\n", 1, 6, "this is not the number of a character"));
CHECK(fails("s: /(a)\\2/\n", 1, 8, "there is no such group"));
CHECK(fails("s: /(?P<a>b)(?P=c)/\n", 1, 17, "there is no such group"));
CHECK(fails("s: /(?(1)a)/\n", 1, 8, "there is no such group"));
CHECK(fails("s: /(a\\1)/\n", 1, 7, "this group has not ended yet"));
CHECK(fails("s: /[b-a]/\n", 1, 6, "this range ends before it begins"));
CHECK(fails("s: /[a-\\d]/\n", 1, 6, "a class can't be the end of a range"));
CHECK(fails("s: /(?P<1>a)/\n", 1, 9, "the name of a group is missing here"));
CHECK(fails("s: /(?P<a)/\n", 1, 10, "the name has to end here"));
CHECK(fails("s: /(?P<a>b)(?P<a>c)/\n", 1, 17, "another group has this name"));
CHECK(fails("s: /(a)(?(1b)c)/\n", 1, 12, "the number has to end here"));
CHECK(fails("s: /(a)(?(1)b|c|d)/\n", 1, 16,
            "a condition has only two branches"));
CHECK(fails("s: /(?z:a)/\n", 1, 7, "there is no such group or flag"));
CHECK(fails("s: /(?-:a)/\n", 1, 8, "a flag is missing here"));
CHECK(fails("s: /(?i-i:a)/\n", 1, 10, "these flags contradict each other"));
CHECK(fails("s: /a(?i)b/\n", 1, 9,
            "the flags of a whole regex go behind its last /"));
CHECK(fails("s: /(?<=a+)b/\n",
            "ctparsing: a look at what comes before needs a fixed length"));
CHECK(fails("s: T\nT: /a|b/ \"c\"\n",
            "ctparsing: a regex with | needs (?:...) around it when something "
            "stands beside it, in 'T'"));

// What a user sees
static constexpr ctll::fixed_string unclosed = "start: word+\nword: /[a-z+/\n";
CHECK(ctparsing::grammar_error<unclosed>() ==
      "ctparsing: the grammar text is not valid Lark at line 2, column 8: this "
      "is "
      "never closed\n"
      "  word: /[a-z+/\n"
      "         ^");
