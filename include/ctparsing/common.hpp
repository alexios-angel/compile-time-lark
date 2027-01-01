#ifndef CTPARSING__COMMON__HPP
#define CTPARSING__COMMON__HPP

#ifndef CTPARSING_IN_A_MODULE
#include <string_view>
#endif

// The terminals of lark's common.lark that %import can name. The reader of the
// grammar reads these regexes, too. They match what lark's own definitions
// match, but have fewer ways to go back. Behind them is the length of lark's
// regex where that is another one, because lark sorts by it.
// tools/ask_lark.py compares it.

namespace ctparsing::detail {

struct common_terminal {
  std::string_view name;
  std::string_view body;
  int length = 0;
};

inline constexpr common_terminal common_terminals[]{
    {"DIGIT", R"(/[0-9]/)"},
    {"HEXDIGIT", R"(/[0-9a-fA-F]/)", 21},
    {"INT", R"(/[0-9]+/)", 10},
    {"SIGNED_INT", R"(/[+-]?[0-9]+/)", 24},
    {"DECIMAL", R"(/(?:[0-9]+\.[0-9]*|\.[0-9]+)/)", 44},
    {"_EXP", R"(/[eE][+-]?[0-9]+/)", 31},
    {"FLOAT",
     R"(/(?:[0-9]+[eE][+-]?[0-9]+|([0-9]+\.[0-9]*|\.[0-9]+)([eE][+-]?[0-9]+)?)/)",
     126},
    {"SIGNED_FLOAT",
     R"(/[+-]?([0-9]+[eE][+-]?[0-9]+|([0-9]+\.[0-9]*|\.[0-9]+)([eE][+-]?[0-9]+)?)/)",
     140},
    {"NUMBER", R"(/([0-9]+(\.[0-9]*)?|\.[0-9]+)([eE][+-]?[0-9]+)?/)", 141},
    {"SIGNED_NUMBER",
     R"(/[+-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)([eE][+-]?[0-9]+)?/)", 155},
    {"_STRING_INNER", R"(/.*?/)"},
    {"_STRING_ESC_INNER", R"(/.*?(?<!\\)(\\\\)*?/)"},
    {"ESCAPED_STRING", R"x(/"[^"\\\n]*(\\.[^"\\\n]*)*"/)x", 20},
    {"LCASE_LETTER", R"(/[a-z]/)"},
    {"UCASE_LETTER", R"(/[A-Z]/)"},
    {"LETTER", R"(/[a-zA-Z]/)", 15},
    {"WORD", R"(/[a-zA-Z]+/)", 20},
    {"CNAME", R"(/[_a-zA-Z][_a-zA-Z0-9]*/)", 53},
    {"WS_INLINE", R"(/[ \t]+/)", 13},
    {"WS", R"(/[ \t\f\r\n]+/)", 12},
    {"CR", R"(/\r/)"},
    {"LF", R"(/\n/)"},
    {"NEWLINE", R"(/(\r?\n)+/)", 12},
    {"SH_COMMENT", R"(/#[^\n]*/)"},
    {"CPP_COMMENT", R"(/\/\/[^\n]*/)"},
    {"C_COMMENT", R"x(/\/\*(?s:.*?)\*\//)x", 13},
    {"SQL_COMMENT", R"(/--[^\n]*/)"},
};

/// The definition of common.<name>, without a body when there is none.
constexpr common_terminal find_common(std::string_view name) noexcept {
  for (const common_terminal &one : common_terminals) {
    if (one.name == name) {
      return one;
    }
  }
  return {};
}

} // namespace ctparsing::detail

#endif
